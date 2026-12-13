#include "Common/Barista.h"
#include <barista/barista.hpp>
#include "input/motion/MotionHandler.h"

#include <atomic>
#include <numbers>
#if BOOST_OS_LINUX
#include <unistd.h>
#endif

namespace Barista
{
namespace
{
	using namespace std::chrono_literals;
	using Clock = std::chrono::steady_clock;

	// The SDK supplies calibrated sensor data. Feed every sample into Cemu's
	// own orientation filter, using the same axes and units as its SDL backend.
	struct Connection
	{
		explicit Connection(uint64 id) : id(id) {}
		const uint64 id;
		std::atomic<int64_t> lastFrameMs{};
		std::mutex motionMutex;
		WiiUMotionHandler motion{};
		uint64 motionRevision{}, receivedNs{};
		uint16 sequence{};

		std::mutex readerMutex;
		uint32 nextRequest{};
		barista_nfc_result scanned{};
		barista::GamePad pad; // Destroy first so callbacks stop before motion is released.

		static void OnInput(const barista_input* input, void* context)
		{
			auto& c = *static_cast<Connection*>(context);
			std::lock_guard lock(c.motionMutex);
			float dt = 0;
			if (c.motionRevision != input->revision || input->received_ns - c.receivedNs >= 500000000)
				c.motion = {};
			else
			{
				const uint16 delta = input->sequence - c.sequence;
				const bool sameHighByte = (c.sequence >> 8) == (input->sequence >> 8);
				if (!delta || (sameHighByte ? uint8(delta) >= 128 : delta >= 32768)) return;
				dt = float(input->received_ns - c.receivedNs) * 1e-9f;
			}
			constexpr float rad = std::numbers::pi_v<float> / 180.f;
			const auto& g = input->gyro_dps;
			const auto& a = input->acceleration_g;
			c.motion.processMotionSample(dt, g[0] * rad, -g[1] * rad, -g[2] * rad, -a[0], a[1], a[2]);
			c.motionRevision = input->revision;
			c.receivedNs = input->received_ns;
			c.sequence = input->sequence;
		}
	};

	std::atomic<std::shared_ptr<Connection>> current;
	std::atomic_bool gameActive{};
	std::mutex configMutex;
	uint64 nextInstance{};
	std::string configuredPath;
	std::vector<uint8> idle;
	bool configured = false;
	std::string openError;

	std::string Endpoint()
	{
#if BOOST_OS_LINUX
		if (!configuredPath.empty()) return configuredPath;
		if (const auto* env = std::getenv("BARISTA_MUG_SOCKET"); env && *env) return env;
#endif
		return GetDefaultSocketPath();
	}

	void Open()
	{
		current.store(nullptr);
		openError.clear();
		if (!configured) return;
		auto client = std::make_shared<Connection>(++nextInstance);
		const auto status = client->pad.Open(Endpoint().c_str());
		if (status != BARISTA_OK)
		{
			openError = barista_status_string(status);
			return;
		}
		client->pad.SetActive(gameActive.load());
		client->pad.SetInputCallback(Connection::OnInput, client.get());
		if (!idle.empty())
			client->pad.SetIdleFrame({ BARISTA_I420, 864, 480, idle.data(), idle.size(), 0 });
		current.store(std::move(client));
	}
}

std::string GetDefaultSocketPath()
{
#if BOOST_OS_LINUX
	return fmt::format("/run/barista/media-{}.sock", geteuid());
#else
	return "barista://local";
#endif
}

void Initialize(std::vector<uint8> rgb, unsigned width, unsigned height, const std::string& path, bool enabled)
{
	std::lock_guard lock(configMutex);
	idle.resize(BARISTA_I420_BYTES);
	if (barista::GamePad::ConvertI420({BARISTA_RGB24, width, height, rgb.data(), rgb.size(), 0},
		idle.data(), idle.size()) != BARISTA_OK)
		idle.clear();
	configuredPath = path;
	configured = enabled;
	Open();
}

void Reconfigure(const std::string& path, bool enabled)
{
	std::lock_guard lock(configMutex);
	if (configured == enabled && configuredPath == path) return;
	configuredPath = path;
	configured = enabled;
	Open();
}

void Reconnect()
{
	std::lock_guard lock(configMutex);
	if (auto c = current.load()) c->pad.Reconnect();
	else Open();
}

void Shutdown()
{
	std::lock_guard lock(configMutex);
	gameActive = false;
	configured = false;
	current.store(nullptr);
	idle.clear();
}

void SetGameActive(bool active)
{
	std::lock_guard lock(configMutex);
	gameActive = active;
	if (auto c = current.load()) c->pad.SetActive(active);
}

Status GetStatus()
{
	std::lock_guard lock(configMutex);
	Status out;
	out.enabled = configured;
	out.effectiveSocketPath = Endpoint();
	out.gameActive = gameActive.load();
	out.rejectionReason = openError;
	if (auto c = current.load())
	{
		barista_stats stats{};
		barista_connection_info info{};
		c->pad.Stats(stats);
		c->pad.ConnectionInfo(info);
		out.connected = info.connected;
		out.socketFileExists = info.endpoint_available;
		out.inputAvailable = info.input_available;
		out.lastInputMsAgo = info.last_input_ms_ago;
		out.framesSent = stats.frames_sent;
		out.audioChunksSent = info.audio_chunks_sent;
		out.inputReportsReceived = stats.input_reports;
		out.rejectionReason = info.rejection_reason;
#if BOOST_OS_LINUX
		barista_app_info holder{};
		if (!out.connected && c->pad.AppInfo(holder, info.endpoint) == BARISTA_OK && holder.pid != uint32(getpid()))
			out.lockHolder = fmt::format("{} (PID {})", holder.name, holder.pid);
#endif
	}
	return out;
}

Session CaptureSession()
{
	if (!gameActive) return {};
	auto c = current.load();
	barista_stats stats{};
	if (!c || c->pad.Stats(stats) != BARISTA_OK || !stats.connected) return {};
	return {c->id, stats.revision};
}

bool WantsFrame()
{
	if (!gameActive) return false;
	auto c = current.load();
	if (!c || !c->pad.Connected()) return false;
	// Bound combined GX2 and OSScreen readbacks without dropping normal 60 Hz output.
	const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
	auto last = c->lastFrameMs.load();
	return now - last >= 14 && c->lastFrameMs.compare_exchange_strong(last, now);
}

void SubmitFrame(std::span<const uint8> rgb, unsigned width, unsigned height, unsigned channels, size_t stride)
{
	if (channels != 3 && channels != 4) return;
	if (auto c = current.load(); c && gameActive)
		c->pad.SubmitVideo({uint32(channels == 4 ? BARISTA_RGBA32 : BARISTA_RGB24), width, height, rgb.data(), rgb.size(), stride});
}

void SubmitAudio(std::span<const sint16> samples, unsigned channels)
{
	auto c = current.load();
	if (!gameActive || !c || channels < 1 || channels > 6 || samples.size() % channels) return;
	const auto frames = samples.size() / channels;
	if (channels == 2)
	{
		c->pad.SubmitAudio(samples.data(), frames);
		return;
	}
	// AX also delivers surround output. Send the front pair or duplicate mono.
	std::array<sint16, 4800 * 2> stereo;
	if (frames > stereo.size() / 2) return;
	for (size_t i = 0; i < frames; ++i)
	{
		stereo[2 * i] = samples[i * channels];
		stereo[2 * i + 1] = samples[i * channels + (channels > 1)];
	}
	c->pad.SubmitAudio(stereo.data(), frames);
}

bool ReadInput(barista_input& report)
{
	auto c = current.load();
	return c && c->pad.ReadInput(report) == BARISTA_OK;
}

MotionSample ReadMotion()
{
	auto c = current.load();
	barista_input input{};
	if (!c || c->pad.ReadInput(input) != BARISTA_OK) return {};
	std::lock_guard lock(c->motionMutex);
	if (c->motionRevision != input.revision) return {};
	return c->motion.getMotionSample();
}

bool ReadTouch(float& x, float& y)
{
	barista_input input{};
	if (!ReadInput(input) || !input.touch_pressure) return false;
	x = input.touch_x;
	y = input.touch_y;
	return true;
}

void SetRumble(bool active)
{
	if (auto c = current.load()) c->pad.SetRumble(active);
}

bool RequestKeyboard(uint32 id, const std::string& title, const std::string& initialText, uint32 limit, bool password)
{
	auto c = current.load();
	return c && c->pad.RequestKeyboard(id, title.c_str(), initialText.c_str(), limit, password) == BARISTA_OK;
}

void CancelKeyboard(uint32 id)
{
	if (auto c = current.load()) c->pad.CancelKeyboard(id);
}

bool ReadKeyboardResult(KeyboardResult& result)
{
	auto c = current.load();
	barista_keyboard_result reply{};
	if (!c || c->pad.PollKeyboard(reply) != BARISTA_OK) return false;
	result = {reply.id, static_cast<KeyboardOutcome>(reply.outcome), reply.text};
	return true;
}

bool CanScanAmiibo()
{
	auto c = current.load();
	return c && (c->pad.Capabilities() & BARISTA_CAP_NFC);
}

namespace
{
	// Only the NFC worker waits. Cemu's emulation thread owns mount and save state.
	AmiiboScanResult Exchange(std::stop_token stop, Session session, bool presence,
		uint32 generation = 0, std::span<const uint8> expected = {}, std::span<const uint8> desired = {})
	{
		AmiiboScanResult result;
		auto c = current.load();
		if (!c || !session.first || c->id != session.first || session != CaptureSession() || stop.stop_requested())
		{
			result.error = "GamePad session changed or cancelled.";
			return result;
		}
		std::unique_lock lock(c->readerMutex, std::try_to_lock);
		if (!lock)
		{
			result.error = "Reader busy.";
			result.retryAfter = 100ms;
			return result;
		}

		// Drain an abandoned request only after it has settled. The SDK refuses
		// new work while a previously dispatched physical write is unresolved.
		barista_nfc_result reply{};
		if (c->pad.PollNfc(reply) == BARISTA_OK) c->scanned = {};
		if (++c->nextRequest == 0) ++c->nextRequest;
		const auto id = c->nextRequest;
		const bool writing = !desired.empty();
		barista_status status;
		if (writing)
		{
			if (generation != c->scanned.generation || !std::ranges::equal(expected, c->scanned.pages))
			{
				result.error = "The mounted amiibo changed. Scan it again.";
				return result;
			}
			status = c->pad.WriteNfc(id, c->scanned, desired.data(), desired.size());
		}
		else if (presence && c->scanned.id)
			status = c->pad.CheckNfc(id, c->scanned);
		else
			status = c->pad.ScanNfc(id, presence ? 1000 : 15000);

		if (status != BARISTA_OK)
		{
			result.error = barista_status_string(status);
			result.noTag = presence && status == BARISTA_STALE;
			if (status == BARISTA_BUSY) result.retryAfter = 100ms;
			return result;
		}

		c->scanned = {};
		while (c->pad.PollNfc(reply) == BARISTA_NO_DATA)
		{
			if (stop.stop_requested() || session != CaptureSession())
			{
				c->pad.CancelNfc(id);
				result.error = writing ? "Save unconfirmed. Scan the amiibo again." : "Scan cancelled.";
				return result;
			}
			std::this_thread::sleep_for(5ms);
		}
		if (reply.id != id || session != CaptureSession() || stop.stop_requested())
		{
			result.error = "The GamePad session changed.";
			return result;
		}
		if (reply.outcome == (writing ? BARISTA_NFC_WRITTEN : BARISTA_NFC_FOUND))
		{
			c->scanned = reply;
			result.generation = reply.generation;
			result.canWrite = (c->pad.Capabilities() & BARISTA_CAP_NFC_WRITE) != 0;
			if (!writing) result.pages.assign(std::begin(reply.pages), std::end(reply.pages));
		}
		else if (reply.outcome == BARISTA_NFC_NO_TAG || reply.outcome == BARISTA_NFC_CHANGED)
		{
			result.noTag = true;
			result.error = "No matching amiibo on the GamePad.";
			result.retryAfter = 100ms;
		}
		else if (reply.outcome == BARISTA_NFC_BUSY)
		{
			result.error = "Reader busy.";
			result.retryAfter = 1s;
		}
		else
			result.error = writing ? "Save unconfirmed. Scan the amiibo again." : "The GamePad could not read the amiibo.";
		return result;
	}
}

AmiiboScanResult ScanAmiibo(std::stop_token stop, Session session)
{
	return Exchange(stop, session, false);
}

AmiiboScanResult CheckAmiiboPresence(std::stop_token stop, Session session)
{
	return Exchange(stop, session, true);
}

AmiiboWriteResult WriteAmiibo(std::stop_token stop, Session session, uint32 generation,
	std::span<const uint8> expected, std::span<const uint8> replacement)
{
	if (expected.size() != BARISTA_NFC_BYTES || replacement.size() != BARISTA_NFC_BYTES)
		return {"Invalid amiibo image.", 0};
	auto result = Exchange(stop, session, false, generation, expected, replacement);
	return {std::move(result.error), result.generation};
}
}
