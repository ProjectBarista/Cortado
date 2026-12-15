#include "wxgui/wxgui.h"
#include "wxgui/BaristaSettings.h"
#include "wxgui/helpers/wxHelpers.h"

#include "Common/Barista.h"
#include "config/CemuConfig.h"

#include <wx/hyperlink.h>
#if BOOST_OS_LINUX
#include "wxHelper.h"
#include <gio/gio.h>
#include <csignal>
#include <sys/prctl.h>
#include <sys/un.h>
#include <wx/choicdlg.h>
#include <wx/filedlg.h>

namespace
{
	// Owned by the application, so closing Settings leaves the GamePad connected.
	GSubprocess* session = nullptr;
	bool stopping = false;

	bool DefaultSocket(const std::string& path)
	{
		return path == "barista://local" || path == Barista::GetDefaultSocketPath();
	}
}
#endif

BaristaSettings::BaristaSettings(wxWindow* parent)
	: wxPanel(parent, wxID_ANY), m_timer(this)
{
	auto* page = new wxBoxSizer(wxVERTICAL);
	m_enabled = new wxCheckBox(this, wxID_ANY, _("Connect to Barista"));
	page->Add(m_enabled, 0, wxALL, 10);
	page->Add(new wxStaticText(this, wxID_ANY,
#if BOOST_OS_LINUX
		_("Pair your Wii U GamePad in Barista first. Start a session here or connect\n"
		  "in Barista using Screen + controller mode.")), 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
#else
		_("Start Barista and connect your Wii U GamePad in Screen + controller mode.\n"
		  "Keep Barista running while you play.")), 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
#endif
	page->Add(new wxHyperlinkCtrl(this, wxID_ANY, _("Barista setup guide"),
		"https://github.com/ProjectBarista/Barista#readme"), 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

#if BOOST_OS_LINUX
	auto* socket = new wxStaticBoxSizer(wxVERTICAL, this, _("Barista socket"));
	auto* box = socket->GetStaticBox();
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	m_socket = new wxTextCtrl(box, wxID_ANY);
	m_socket->SetHint(wxString::FromUTF8(Barista::GetDefaultSocketPath()));
	row->Add(m_socket, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
	auto* browse = new wxButton(box, wxID_ANY, _("Browse..."));
	browse->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
	{
		wxFileDialog dialog(this, _("Select the Barista socket"), "/run/barista", wxEmptyString,
			_("Socket files (*.sock)|*.sock|All files (*.*)|*"), wxFD_OPEN);
		if (dialog.ShowModal() == wxID_OK)
			m_socket->SetValue(dialog.GetPath());
	});
	row->Add(browse, 0, wxRIGHT, 5);
	auto* reset = new wxButton(box, wxID_ANY, _("Use default"));
	reset->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { m_socket->Clear(); });
	row->Add(reset);
	socket->Add(row, 0, wxEXPAND | wxALL, 5);
	socket->Add(new wxStaticText(box, wxID_ANY, _("Leave blank to use your default socket.")), 0, wxALL, 5);
	page->Add(socket, 0, wxEXPAND | wxALL, 5);
	m_socket->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateStatus(); });
#endif

	auto* status = new wxStaticBoxSizer(wxVERTICAL, this, _("Status"));
	auto* grid = new wxFlexGridSizer(2, 6, 12);
	grid->AddGrowableCol(1);
	auto addStatus = [&](const wxString& label)
	{
		auto* parentBox = status->GetStaticBox();
		grid->Add(new wxStaticText(parentBox, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
		auto* text = new wxStaticText(parentBox, wxID_ANY, "-", wxDefaultPosition,
			wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
		grid->Add(text, 0, wxEXPAND);
		return text;
	};
	m_connection = addStatus(_("Connection"));
#if BOOST_OS_LINUX
	m_endpoint = addStatus(_("Current socket"));
#endif
	m_stream = addStatus(_("GamePad screen"));
	m_input = addStatus(_("GamePad input"));
	m_counts = addStatus(_("Activity"));
	status->Add(grid, 0, wxEXPAND | wxALL, 5);
	m_reconnect = new wxButton(status->GetStaticBox(), wxID_ANY, _("Reconnect"));
	m_reconnect->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
	{
		if (!Store())
			Barista::Reconnect();
		UpdateStatus();
	});
#if BOOST_OS_LINUX
	auto* actions = new wxBoxSizer(wxHORIZONTAL);
	actions->Add(m_reconnect, 0, wxRIGHT, 5);
	m_session = new wxButton(status->GetStaticBox(), wxID_ANY, _("Start GamePad session..."));
	m_session->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
	{
		if (session)
			StopSession();
		else
			StartSession();
		UpdateStatus();
	});
	actions->Add(m_session);
	status->Add(actions, 0, wxALL, 5);
#else
	status->Add(m_reconnect, 0, wxALL, 5);
#endif
	page->Add(status, 0, wxEXPAND | wxALL, 5);
	SetSizerAndFit(page);

	m_enabled->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&)
	{
		Store();
		UpdateStatus();
	});
	Bind(wxEVT_TIMER, [this](wxTimerEvent&)
	{
		if (IsShownOnScreen())
			UpdateStatus();
	}, m_timer.GetId());
	m_timer.Start(1000);
}

void BaristaSettings::Load()
{
	const auto& config = GetConfig().barista;
	m_enabled->SetValue(config.enabled.GetValue());
#if BOOST_OS_LINUX
	m_socket->ChangeValue(wxString::FromUTF8(config.socket_path.GetValue()));
#endif
	UpdateStatus();
}

bool BaristaSettings::ValidPath() const
{
#if BOOST_OS_LINUX
	const auto path = m_socket->GetValue().utf8_string();
	return path.empty() || path == "barista://local" ||
		(path.starts_with('/') && path.size() < sizeof(sockaddr_un::sun_path));
#else
	return true;
#endif
}

bool BaristaSettings::Validate()
{
	if (!m_enabled->IsChecked() || ValidPath())
		return true;
	wxMessageBox(_("Enter an absolute Barista socket path of up to 107 bytes or leave it blank to use the default."),
		_("Barista socket"), wxOK | wxICON_WARNING, this);
	return false;
}

bool BaristaSettings::Store()
{
	auto& config = GetConfig().barista;
	const bool enabled = m_enabled->IsChecked();
	auto path = config.socket_path.GetValue();
#if BOOST_OS_LINUX
	if (ValidPath())
		path = m_socket->GetValue().utf8_string();
#endif
	if (enabled == config.enabled.GetValue() && path == config.socket_path.GetValue())
		return false;
	config.enabled = enabled;
	config.socket_path = path;
	Barista::Reconfigure(path, enabled);
#if BOOST_OS_LINUX
	if (session && (!enabled || !DefaultSocket(Barista::GetStatus().effectiveSocketPath)))
		StopSession();
#endif
	return true;
}

#if BOOST_OS_LINUX
void BaristaSettings::StartSession()
{
	Store();
	const auto status = Barista::GetStatus();
	if (!DefaultSocket(status.effectiveSocketPath))
	{
		wxMessageBox(_("Select the default Barista socket to start a GamePad session from Cortado."), _("Barista"), wxOK | wxICON_INFORMATION, this);
		return;
	}
	if (!status.enabled || status.connected || !status.lockHolder.empty())
		return;

	wxArrayString adapters;
	std::error_code ec;
	for (fs::directory_iterator it("/sys/class/net", ec), end; !ec && it != end; it.increment(ec))
	{
		std::error_code error;
		if (fs::exists(it->path() / "phy80211", error))
			adapters.Add(wxHelper::FromPath(it->path().filename()));
	}
	if (adapters.empty())
	{
		wxMessageBox(_("No Wi-Fi adapter found. Connect the adapter you use for Barista and try again."), _("Barista"), wxOK | wxICON_INFORMATION, this);
		return;
	}
	adapters.Sort();
	wxSingleChoiceDialog dialog(this, _("Choose the Wi-Fi adapter for the GamePad. Barista takes control of this adapter until the session ends."),
		_("Start GamePad session"), adapters);
	if (dialog.ShowModal() != wxID_OK)
		return;

	// The foreground CLI owns the service session. Signal only this child, never a global CLI owner.
	auto* launcher = g_subprocess_launcher_new(GSubprocessFlags(G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE));
	g_subprocess_launcher_set_child_setup(launcher, [](gpointer) { prctl(PR_SET_PDEATHSIG, SIGTERM); }, nullptr, nullptr);
	GError* error = nullptr;
	session = g_subprocess_launcher_spawn(launcher, &error, "barista-cli", "--start", "--interface",
		dialog.GetStringSelection().utf8_string().c_str(), nullptr);
	g_object_unref(launcher);
	if (!session)
	{
		wxMessageBox(_("Could not start barista-cli. Check that Barista is installed.") + "\n" + wxString::FromUTF8(error->message),
			_("Barista"), wxOK | wxICON_ERROR, this);
		g_error_free(error);
		return;
	}
	g_subprocess_communicate_utf8_async(session, nullptr, nullptr, [](GObject*, GAsyncResult* result, gpointer)
	{
		char* details = nullptr;
		const bool ok = g_subprocess_communicate_utf8_finish(session, result, nullptr, &details, nullptr) && g_subprocess_get_successful(session);
		const bool report = !ok && !stopping;
		g_clear_object(&session);
		stopping = false;
		if (report)
			wxMessageBox(details && *details ? wxString::FromUTF8(details) : _("The Barista session failed."), _("Barista"), wxOK | wxICON_ERROR);
		g_free(details);
	}, nullptr);
}

void BaristaSettings::StopSession()
{
	if (session && !stopping)
	{
		stopping = true;
		g_subprocess_send_signal(session, SIGTERM);
	}
}
#endif

void BaristaSettings::UpdateStatus()
{
	const auto status = Barista::GetStatus();
	const bool enabled = m_enabled->IsChecked();
	const bool connected = enabled && status.connected;
	m_reconnect->Enable(enabled && ValidPath());
#if BOOST_OS_LINUX
	m_endpoint->SetLabelText(wxString::FromUTF8(status.effectiveSocketPath));
	m_session->SetLabel(stopping ? _("Stopping...") : !session ? _("Start GamePad session...") :
		connected ? _("Stop GamePad session") : _("Cancel session"));
	m_session->Enable(!stopping && (session || (enabled && ValidPath() && !connected && status.lockHolder.empty())));
#endif
	wxString connection;
	if (!enabled)
		connection = _("Disabled");
#if BOOST_OS_LINUX
	else if (!ValidPath())
		connection = _("Enter a valid socket path.");
	else if (m_socket->GetValue().utf8_string() != GetConfig().barista.socket_path.GetValue())
		connection = _("Reconnect or close settings to apply the new path.");
#endif
	else if (connected)
		connection = _("Connected");
	else if (!status.rejectionReason.empty())
		connection = wxString::FromUTF8(status.rejectionReason);
	else if (!status.lockHolder.empty())
		connection = formatWxString(_("In use by {}"), status.lockHolder);
#if BOOST_OS_LINUX
	else if (status.socketFileExists)
		connection = _("Connecting to Barista");
#endif
	else
		connection = _("Waiting for Barista");
	m_connection->SetLabelText(connection);
	m_stream->SetLabel(connected ? (status.gameActive ? _("Streaming") : _("Idle logo")) : _("Offline"));
	m_input->SetLabel(!connected ? _("Offline") : !status.inputAvailable ? _("Waiting for input") :
		formatWxString(_("Last report {} ms ago"), status.lastInputMsAgo));
	m_counts->SetLabel(connected ? formatWxString(_("{} frames, {} audio packets, {} input reports"),
		status.framesSent, status.audioChunksSent, status.inputReportsReceived) : wxString("-"));
}
