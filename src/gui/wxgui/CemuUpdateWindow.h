#pragma once

#include "CortadoRelease.h"

#include <wx/dialog.h>
#include <wx/stattext.h>
#include <wx/gauge.h>
#include <wx/hyperlink.h>
#include <curl/system.h>

class CemuUpdateWindow : public wxDialog
{
public:
	CemuUpdateWindow(wxWindow* parent);
	~CemuUpdateWindow();

	static std::future<bool> IsUpdateAvailableAsync();

private:
	wxStaticText* m_text;
	wxGauge* m_gauge;
	wxButton* m_cancelButton, *m_updateButton;
	wxHyperlinkCtrl* m_changelog;

	void OnUpdateButton(const wxCommandEvent& event);
	void OnCancelButton(const wxCommandEvent& event);
	void OnClose(wxCloseEvent& event);
	void OnResult(wxCommandEvent& event);
	void OnGaugeUpdate(wxCommandEvent& event);

	enum class WorkerOrder
	{
		Idle,
		Exit,
		UpdateVersion,
	};
	enum class Result
	{
		ManualCheck,
		CheckError,
		NoUpdateAvailable,
		ManualUpdate,
		UpdateAvailable,
		UpdateDownloadError,
		Extracting,
		Applying,
		InstallError,
		Success,
	};

	static Result QueryUpdateInfo(Cortado::Release& release);
	static int ProgressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow);
	bool DownloadUpdateFile(const fs::path& filename);
#if BOOST_OS_WINDOWS
	bool ExtractZipUpdate(const fs::path& zipname, const fs::path& targetpath);
#endif
	Result InstallUpdate();
	void WorkerThread();
	void SubmitWorkerResult(Result newWorkerState);
	void SubmitProgress(int percent);

	std::mutex m_mutex;
	std::condition_variable m_condition;
	std::atomic<WorkerOrder> m_order = WorkerOrder::Idle;
	Cortado::Release m_release;
	int m_lastPercent = -1;

	std::thread m_thread;
	fs::path m_restartFile;
	bool m_restartRequired = false;
};
