#include "wxgui/CemuUpdateWindow.h"

#include "Common/version.h"
#include "util/helpers/helpers.h"
#include "util/helpers/ZipArchive.h"
#include "config/ActiveSettings.h"
#include "Common/FileStream.h"
#include "wxCemuConfig.h"
#include "CemuApp.h"

#include <wx/sizer.h>
#include <wx/button.h>

#include <curl/curl.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

wxDECLARE_EVENT(wxEVT_RESULT, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_RESULT, wxCommandEvent);

wxDECLARE_EVENT(wxEVT_PROGRESS, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_PROGRESS, wxCommandEvent);

CemuUpdateWindow::CemuUpdateWindow(wxWindow* parent)
	: wxDialog(parent, wxID_ANY, _("Cortado update"), wxDefaultPosition, wxDefaultSize,
		wxCAPTION | wxMINIMIZE_BOX | wxSYSTEM_MENU | wxTAB_TRAVERSAL | wxCLOSE_BOX)
{
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	m_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(500, 20), wxGA_HORIZONTAL);
	m_gauge->SetValue(0);
	sizer->Add(m_gauge, 0, wxALL | wxEXPAND, 5);

	auto* rows = new wxFlexGridSizer(0, 2, 0, 0);
	rows->AddGrowableCol(1);

	m_text = new wxStaticText(this, wxID_ANY, _("Checking for latest version..."));
	rows->Add(m_text, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);

	{
		auto* right_side = new wxBoxSizer(wxHORIZONTAL);

		m_updateButton = new wxButton(this, wxID_ANY, _("Update"));
		m_updateButton->Bind(wxEVT_BUTTON, &CemuUpdateWindow::OnUpdateButton, this);
		right_side->Add(m_updateButton, 0, wxALL, 5);

		m_cancelButton = new wxButton(this, wxID_ANY, _("Cancel"));
		m_cancelButton->Bind(wxEVT_BUTTON, &CemuUpdateWindow::OnCancelButton, this);
		right_side->Add(m_cancelButton, 0, wxALL, 5);

		rows->Add(right_side, 1, wxALIGN_RIGHT, 5);
	}

	m_changelog = new wxHyperlinkCtrl(this, wxID_ANY, _("Changelog"), wxEmptyString);
	rows->Add(m_changelog, 0, wxLEFT | wxBOTTOM | wxRIGHT | wxEXPAND, 5);

	sizer->Add(rows, 0, wxALL | wxEXPAND, 5);

	SetSizerAndFit(sizer);
	Centre(wxBOTH);

	Bind(wxEVT_CLOSE_WINDOW, &CemuUpdateWindow::OnClose, this);
	Bind(wxEVT_RESULT, &CemuUpdateWindow::OnResult, this);
	Bind(wxEVT_PROGRESS, &CemuUpdateWindow::OnGaugeUpdate, this);
	m_thread = std::thread(&CemuUpdateWindow::WorkerThread, this);

	m_updateButton->Hide();
	m_changelog->Hide();
}

CemuUpdateWindow::~CemuUpdateWindow()
{
	{
		std::lock_guard lock(m_mutex);
		m_order = WorkerOrder::Exit;
	}
	m_condition.notify_one();
	if (m_thread.joinable())
		m_thread.join();
}

namespace
{
	using CurlHandle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;

	CurlHandle OpenRequest(const char* url)
	{
		CurlHandle curl(curl_easy_init(), curl_easy_cleanup);
		if (!curl)
			return curl;
		curl_easy_setopt(curl.get(), CURLOPT_URL, url);
		curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, BUILD_VERSION_WITH_NAME_STRING);
		curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
		curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
		curl_easy_setopt(curl.get(), CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
#if LIBCURL_VERSION_NUM >= 0x075500
		curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
		curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https");
#else
		curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
		curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
#endif
		curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
		curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
		curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
		return curl;
	}

	bool PerformRequest(CURL* curl)
	{
		const auto code = curl_easy_perform(curl);
		long status = 0;
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		if (code != CURLE_OK || status != 200)
		{
			cemuLog_log(LogType::Force, "Cortado update request failed (HTTP {}, {})", status, curl_easy_strerror(code));
			return false;
		}
		return true;
	}

	bool IsAppImage()
	{
		const auto* path = std::getenv("APPIMAGE");
		return path && *path;
	}
}

CemuUpdateWindow::Result CemuUpdateWindow::QueryUpdateInfo(Cortado::Release& release)
{
	// A hash-only development build has no ordered version. Do not offer a
	// possible downgrade or replace a source build with a release binary.
#if EMULATOR_VERSION_MAJOR == 0 || !defined(ARCH_X86_64) || !(BOOST_OS_WINDOWS || BOOST_OS_LINUX)
	return Result::ManualCheck;
#else
#if BOOST_OS_WINDOWS
	constexpr auto suffix = "-windows-x64.zip";
#else
	const auto suffix = IsAppImage() ? "-x86_64.AppImage" : "-ubuntu-22.04-x64.zip";
#endif
	auto curl = OpenRequest("https://api.github.com/repos/" CORTADO_REPO "/releases?per_page=30");
	if (!curl)
		return Result::CheckError;

	std::string json;
	auto write = +[](char* ptr, size_t size, size_t count, void* data) -> size_t
	{
		auto& buffer = *static_cast<std::string*>(data);
		const auto bytes = size * count;
		if (bytes > 8 * 1024 * 1024 - buffer.size())
			return 0;
		buffer.append(ptr, bytes);
		return bytes;
	};
	curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 15L);
	curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write);
	curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &json);
	if (!PerformRequest(curl.get()))
		return Result::CheckError;

	const Cortado::Version installed{EMULATOR_VERSION_MAJOR, EMULATOR_VERSION_MINOR};
	switch (Cortado::SelectRelease(json, installed, GetWxGUIConfig().receive_untested_updates, suffix, release))
	{
	case Cortado::CheckResult::Available:
#if BOOST_OS_LINUX
		if (!IsAppImage())
			return Result::ManualUpdate;
#endif
		return Result::UpdateAvailable;
	case Cortado::CheckResult::Current:
		return Result::NoUpdateAvailable;
	default:
		cemuLog_log(LogType::Force, "Invalid Cortado release metadata or missing SHA-256 digest");
		return Result::CheckError;
	}
#endif
}

std::future<bool> CemuUpdateWindow::IsUpdateAvailableAsync()
{
	return std::async(std::launch::async, []()
	{
		Cortado::Release release;
		const auto result = QueryUpdateInfo(release);
		return result == Result::UpdateAvailable || result == Result::ManualUpdate;
	});
}

int CemuUpdateWindow::ProgressCallback(void* clientp, curl_off_t, curl_off_t downloaded, curl_off_t, curl_off_t)
{
	auto* window = static_cast<CemuUpdateWindow*>(clientp);
	if (window->m_order == WorkerOrder::Exit)
		return 1;
	const int percent = static_cast<int>(downloaded * 100 / window->m_release.size);
	if (percent != window->m_lastPercent && percent <= 100)
		window->SubmitProgress(percent);
	return 0;
}

void CemuUpdateWindow::SubmitProgress(int percent)
{
	m_lastPercent = percent;
	auto* event = new wxCommandEvent(wxEVT_PROGRESS);
	event->SetInt(percent);
	wxQueueEvent(this, event);
}

void CemuUpdateWindow::SubmitWorkerResult(Result newWorkerState)
{
	auto* event = new wxCommandEvent(wxEVT_RESULT);
	event->SetInt((int)newWorkerState);
	wxQueueEvent(this, event);
}

bool CemuUpdateWindow::DownloadUpdateFile(const fs::path& filename)
{
	auto curl = OpenRequest(m_release.downloadUrl.c_str());
	if (!curl)
		return false;
	curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1024L);
	curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 30L);
	curl_easy_setopt(curl.get(), CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(m_release.size));
	curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, ProgressCallback);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, this);

	{
		std::vector<uint8> buffer;
		buffer.reserve(m_release.size);
		auto write = +[](char* ptr, size_t size, size_t count, void* data) -> size_t
		{
			auto& buffer = *static_cast<std::vector<uint8>*>(data);
			const auto bytes = size * count;
			if (bytes > buffer.capacity() - buffer.size())
				return 0;
			buffer.insert(buffer.end(), ptr, ptr + bytes);
			return bytes;
		};
		curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write);
		curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &buffer);
		if (!PerformRequest(curl.get()) || buffer.size() != m_release.size || m_order == WorkerOrder::Exit)
			return false;
		if (!FileStream::WriteFileAtomic(filename, buffer))
		{
			cemuLog_log(LogType::Force, "Failed to store Cortado update file");
			return false;
		}
	}

	// Verify the exact bytes on disk before extracting or executing anything.
	auto file = FileStream::LoadIntoMemory(filename);
	std::array<uint8_t, 32> hash{};
	if (!file || file->size() != m_release.size ||
	    EVP_Q_digest(nullptr, "SHA256", nullptr, file->data(), file->size(), hash.data(), nullptr) != 1 ||
	    hash != m_release.sha256)
	{
		cemuLog_log(LogType::Force, "Cortado update failed SHA-256 verification");
		return false;
	}
	return true;
}

#if BOOST_OS_WINDOWS
bool CemuUpdateWindow::ExtractZipUpdate(const fs::path& zipname, const fs::path& targetpath)
{
	ZipArchive archive(zipname);
	if (!archive.IsValid())
		return false;

	// Check every payload and its CRC before replacing anything. ZipArchive
	// already excludes directories, '..' components and backslashes.
	const std::string prefix = "Cortado_" + m_release.version + "/";
	const fs::path root = fs::canonical(targetpath);
	std::vector<std::pair<size_t, fs::path>> files;
	std::optional<size_t> exe;
	uintmax_t required = 0;
	for (size_t i = 0; i < archive.GetNumEntries(); ++i)
	{
		if (m_order == WorkerOrder::Exit)
			return false;

		ZipArchive::ZipFileEntry entry;
		if (!archive.GetFileEntryByIndex(i, entry))
			continue;
		if (!entry.fullPath.starts_with(prefix))
			return false;
		const auto name = entry.fullPath.substr(prefix.size());
		if (name.find(':') != std::string_view::npos ||
		    !(name == "Cortado.exe" || name == "Cortado.pdb" || name == "LICENSE.txt" ||
		      name == "NOTICE.md" || name == "SOURCE.md" || name.starts_with("licenses/") ||
		      name.starts_with("resources/") || name.starts_with("gameProfiles/")))
			return false;
		const auto target = root / _utf8ToPath(name);
		if (fs::weakly_canonical(target) != target)
			return false;

		std::vector<uint8> data;
		if (!archive.ExtractIntoMemoryByIndex(i, data))
			return false;
		required += data.size();
		if (name == "Cortado.exe")
		{
			if (exe || data.empty())
				return false;
			exe = i;
		}
		else
			files.emplace_back(i, target);
	}

	if (!exe || fs::space(root).available < required || m_order == WorkerOrder::Exit)
		return false;
	// Update the executable last so a failed resource write can be retried
	// from the currently installed version.
	files.emplace_back(*exe, root / "Cortado.exe");
	SubmitWorkerResult(Result::Applying);
	size_t completed = 0;
	for (const auto& [index, target] : files)
	{
		fs::create_directories(target.parent_path());
		std::vector<uint8> data;
		if (!archive.ExtractIntoMemoryByIndex(index, data) ||
		    !FileStream::WriteFileAtomic(target, data, true))
		{
			cemuLog_log(LogType::Force, "Failed to update {}", _pathToUtf8(target));
			return false;
		}
		const auto percent = static_cast<int>(++completed * 100 / files.size());
		if (percent != m_lastPercent)
			SubmitProgress(percent);
	}
	m_restartFile = root / "Cortado.exe";
	return true;
}
#endif

CemuUpdateWindow::Result CemuUpdateWindow::InstallUpdate()
{
	// Stage beside the program. This keeps AppImage replacement atomic even
	// when the system temporary folder lives on a different filesystem.
	const auto executable = ActiveSettings::GetExecutablePath();
	uint64_t nonce;
	if (RAND_bytes(reinterpret_cast<unsigned char*>(&nonce), sizeof(nonce)) != 1)
		return Result::InstallError;
	const auto staging = executable.parent_path() / (".cortado-update-" + std::to_string(nonce));
	if (!fs::create_directory(staging))
		return Result::InstallError;
	const auto file = staging / "download";
	const auto backup = staging / "backup";
	stdx::scope_exit cleanup([&]()
	{
		std::error_code ec;
		fs::remove(file, ec);
		fs::remove(backup, ec);
		fs::remove(staging, ec);
	});

	if (!DownloadUpdateFile(file) || m_order == WorkerOrder::Exit)
		return Result::UpdateDownloadError;
#if BOOST_OS_WINDOWS
	SubmitWorkerResult(Result::Extracting);
	if (!ExtractZipUpdate(file, executable.parent_path()))
		return Result::InstallError;
#elif BOOST_OS_LINUX
	if (!IsAppImage())
		return Result::InstallError;
	SubmitWorkerResult(Result::Applying);
	const auto permissions = fs::status(executable).permissions() & fs::perms::all;
	fs::permissions(file, permissions | fs::perms::owner_exec);

	// Keep a rollback copy without moving the running AppImage out of the way.
	std::error_code ec;
	fs::create_hard_link(executable, backup, ec);
	if (ec)
		fs::copy_file(executable, backup);
	auto backupPath = executable;
	backupPath += ".backup";
	fs::rename(backup, backupPath);
	fs::rename(file, executable);
	m_restartFile = executable;
#else
	return Result::InstallError;
#endif
	return Result::Success;
}

void CemuUpdateWindow::WorkerThread()
{
	cemuLog_createLogFile(false);
	SubmitWorkerResult(QueryUpdateInfo(m_release));
	while (true)
	{
		std::unique_lock lock(m_mutex);
		m_condition.wait(lock, [this] { return m_order != WorkerOrder::Idle; });
		if (m_order == WorkerOrder::Exit)
			return;
		m_order = WorkerOrder::Idle;
		lock.unlock();

		try
		{
			SubmitWorkerResult(InstallUpdate());
		}
		catch (const std::exception& ex)
		{
			cemuLog_log(LogType::Force, "Failed to install Cortado update: {}", ex.what());
			SubmitWorkerResult(Result::InstallError);
		}
	}
}

void CemuUpdateWindow::OnClose(wxCloseEvent& event)
{
	event.Skip();
	if (m_restartRequired)
		wxGetApp().RequestRestart(m_restartFile);
}

void CemuUpdateWindow::OnResult(wxCommandEvent& event)
{
	const auto result = static_cast<Result>(event.GetInt());
	switch (result)
	{
	case Result::ManualCheck:
	case Result::CheckError:
		m_cancelButton->SetLabel(_("Exit"));
		m_text->SetLabel(result == Result::ManualCheck ?
			_("This build requires manual updates.") : _("Couldn't check for Cortado updates."));
		m_changelog->SetURL(CORTADO_URL "/releases");
		m_changelog->SetLabel(_("View Cortado releases"));
		m_changelog->Show();
		break;
	case Result::NoUpdateAvailable:
		m_cancelButton->SetLabel(_("Exit"));
		m_text->SetLabel(_("No update available!"));
		m_gauge->SetValue(100);
		break;
	case Result::ManualUpdate:
	case Result::UpdateAvailable:
		m_changelog->SetURL(m_release.changelogUrl);
		m_changelog->Show();
		m_updateButton->Show(result == Result::UpdateAvailable);
		if (result == Result::ManualUpdate)
			m_changelog->SetLabel(_("Download from GitHub"));
		m_text->SetLabel(wxString::Format(_("Cortado %s is available."), wxString::FromUTF8(m_release.version)));
		m_cancelButton->SetLabel(_("Exit"));
		break;
	case Result::Extracting:
		m_text->SetLabel(_("Extracting update..."));
		m_gauge->SetValue(0);
		break;
	case Result::UpdateDownloadError:
		m_updateButton->Enable();
		m_cancelButton->Enable();
		m_text->SetLabel(_("Couldn't download or verify the update."));
		break;
	case Result::Applying:
		m_text->SetLabel(_("Applying update..."));
		m_gauge->SetValue(0);
		m_cancelButton->Disable();
		break;
	case Result::InstallError:
		m_updateButton->Enable();
		m_cancelButton->Enable();
		m_text->SetLabel(_("Couldn't install the update."));
		break;
	case Result::Success:
		m_cancelButton->Enable();
		m_updateButton->Hide();
		m_gauge->SetValue(100);
		m_text->SetLabel(_("Success"));
		m_cancelButton->SetLabel(_("Restart"));
		m_restartRequired = true;
		break;
	}
	GetSizer()->Fit(this);
	Layout();
}

void CemuUpdateWindow::OnGaugeUpdate(wxCommandEvent& event)
{
	m_gauge->SetValue(event.GetInt());
}

void CemuUpdateWindow::OnUpdateButton(const wxCommandEvent& event)
{
	std::unique_lock lock(m_mutex);
	m_order = WorkerOrder::UpdateVersion;
	m_condition.notify_one();
	m_updateButton->Disable();
	m_cancelButton->SetLabel(_("Cancel"));
	m_text->SetLabel(_("Downloading update..."));
}

void CemuUpdateWindow::OnCancelButton(const wxCommandEvent& event)
{
	Close();
}
