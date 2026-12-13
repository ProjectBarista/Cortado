#pragma once

#include <wx/panel.h>
#include <wx/timer.h>

class wxButton;
class wxCheckBox;
class wxStaticText;
class wxTextCtrl;

class BaristaSettings final : public wxPanel
{
public:
	explicit BaristaSettings(wxWindow* parent);
	void Load();
	bool Store();
	bool Validate() override;
#if BOOST_OS_LINUX
	static void StopSession();
#endif

private:
	void UpdateStatus();
	bool ValidPath() const;

	wxCheckBox* m_enabled;
#if BOOST_OS_LINUX
	void StartSession();
	wxButton* m_session;
	wxTextCtrl* m_socket;
	wxStaticText* m_endpoint;
#endif
	wxButton* m_reconnect;
	wxStaticText* m_connection;
	wxStaticText* m_stream;
	wxStaticText* m_input;
	wxStaticText* m_counts;
	wxTimer m_timer;
};
