#pragma once

#include <span>
#include <utility>

namespace Barista
{
using Session = std::pair<uint64, uint64>; // SDK instance and connection revision
}

#ifdef CEMU_HAS_BARISTA
#include <barista/barista.h>
#include <chrono>
#include <stop_token>
#include <string>
#include <vector>

class MotionSample;

namespace Barista
{
struct Status
{
	bool enabled{}, connected{}, socketFileExists{}, gameActive{}, inputAvailable{};
	std::string effectiveSocketPath;
	uint64 framesSent{}, audioChunksSent{}, inputReportsReceived{};
	sint64 lastInputMsAgo = -1;
	std::string rejectionReason, lockHolder;
};

void Initialize(std::vector<uint8> idleRgb, unsigned width, unsigned height, const std::string& path, bool enabled);
void Reconfigure(const std::string& path, bool enabled);
void Reconnect();
void Shutdown();
std::string GetDefaultSocketPath();
Status GetStatus();
void SetGameActive(bool active);

Session CaptureSession();
bool WantsFrame();
void SubmitFrame(std::span<const uint8> rgb, unsigned width, unsigned height, unsigned channels = 3, size_t stride = 0);
void SubmitAudio(std::span<const sint16> samples, unsigned channels);

bool ReadInput(barista_input& report);
MotionSample ReadMotion();
bool ReadTouch(float& x, float& y);
void SetRumble(bool active);

enum class KeyboardOutcome { Submitted, Cancelled, Busy };
struct KeyboardResult
{
	uint32 id{};
	KeyboardOutcome outcome = KeyboardOutcome::Cancelled;
	std::string text;
};
bool RequestKeyboard(uint32 id, const std::string& title, const std::string& initialText, uint32 maxCharacters, bool password);
void CancelKeyboard(uint32 id);
bool ReadKeyboardResult(KeyboardResult& result);

struct AmiiboScanResult
{
	std::vector<uint8> pages;
	uint32 generation{};
	std::string error;
	std::chrono::milliseconds retryAfter{};
	bool canWrite{}, noTag{};
};
struct AmiiboWriteResult
{
	std::string error;
	uint32 generation{};
};
bool CanScanAmiibo();
AmiiboScanResult ScanAmiibo(std::stop_token stop, Session session);
AmiiboScanResult CheckAmiiboPresence(std::stop_token stop, Session session);
AmiiboWriteResult WriteAmiibo(std::stop_token stop, Session session, uint32 generation,
	std::span<const uint8> expected, std::span<const uint8> replacement);
}
#else
namespace Barista
{
inline Session CaptureSession() { return {}; }
inline bool WantsFrame() { return false; }
inline void SubmitFrame(std::span<const uint8>, unsigned, unsigned, unsigned = 3, size_t = 0) {}
inline void SubmitAudio(std::span<const sint16>, unsigned) {}
}
#endif
