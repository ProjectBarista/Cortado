#include "BaristaAmiibo.h"

#if defined(CEMU_HAS_BARISTA)
#include "Common/Barista.h"
#include "nn_nfp.h"
#include <algorithm>
#include <atomic>
#include <future>

namespace PhysicalAmiibo
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;
		struct ScanRequest
		{
			uint64 detectionId{};
			Barista::Session session{};
			bool operator==(const ScanRequest&) const = default;
		};

		// The scheduler owns this state. The menu can request a retry without starting a second reader.
		std::atomic<uint64> manualRequest{};
		ScanRequest lastAttempt;
		std::stop_source cancel;
		std::future<Barista::AmiiboScanResult> pending;
		Clock::time_point nextCheck{};
	}

	void RequestScan(uint64 detectionId)
	{
		manualRequest.store(detectionId);
	}

	void Update(uint64 detectionId)
	{
		if (!detectionId && !pending.valid())
			return;
		if (pending.valid() && detectionId != lastAttempt.detectionId)
			cancel.request_stop();
		const auto now = Clock::now();
		if (now < nextCheck)
			return;
		nextCheck = now + 100ms;

		ScanRequest request{detectionId, Barista::CaptureSession()};
		if (!Barista::CanScanAmiibo())
			request.session = {};
		const bool manual = manualRequest.exchange(0) == detectionId && detectionId != 0;
		if (pending.valid())
		{
			if (request != lastAttempt)
				cancel.request_stop();
			if (pending.wait_for(0s) != std::future_status::ready)
				return;
			Barista::AmiiboScanResult result;
			try
			{
				result = pending.get();
			}
			catch (const std::exception& e)
			{
				result.error = e.what();
			}
			if (!cancel.stop_requested() && request == lastAttempt)
			{
				if (result.noTag || result.retryAfter.count() > 0)
				{
					lastAttempt = {};
					nextCheck = now + std::max(100ms, result.retryAfter);
					return;
				}
				if (!result.error.empty())
					cemuLog_log(LogType::Force, "Barista amiibo scan: {}", result.error);
				else if (nnNfp_touchAmiibo(result.pages, detectionId, request.session, result.generation, result.canWrite))
					return;
				else
					cemuLog_log(LogType::Force, "Barista amiibo scan: Cortado could not load the tag.");
			}
			else
				lastAttempt = {};
		}
		if (!request.detectionId || !request.session.first || (request == lastAttempt && !manual))
			return;
		lastAttempt = request;
		cancel = std::stop_source{};
		try
		{
			pending = std::async(std::launch::async, Barista::ScanAmiibo, cancel.get_token(), request.session);
		}
		catch (const std::system_error& error)
		{
			cemuLog_log(LogType::Force, "Could not start Barista amiibo scan: {}", error.what());
		}
	}

	void Reset()
	{
		cancel.request_stop();
		pending = {};
		manualRequest.store(0);
		lastAttempt = {};
		nextCheck = {};
	}
}
#endif
