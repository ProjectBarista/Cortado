#pragma once

#include "Common/Cortado.h"

#include <rapidjson/document.h>
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Cortado
{
	using Version = std::pair<unsigned, unsigned>;

	struct Release
	{
		std::string version;
		std::string downloadUrl;
		std::string changelogUrl;
		std::array<uint8_t, 32> sha256{};
		uint64_t size = 0;
	};

	enum class CheckResult
	{
		Current,
		Available,
		Invalid
	};

	inline std::optional<Version> ParseTag(std::string_view tag)
	{
		// Release builds embed the two numeric components of v<major>.<minor>.
		if (!tag.starts_with('v'))
			return {};
		tag.remove_prefix(1);
		const auto dot = tag.find('.');
		if (dot == std::string_view::npos)
			return {};

		auto parse = [](std::string_view part, unsigned& value)
		{
			if (part.empty() || (part.size() > 1 && part.front() == '0'))
				return false;
			const auto end = part.data() + part.size();
			const auto [ptr, ec] = std::from_chars(part.data(), end, value);
			return ec == std::errc{} && ptr == end;
		};
		Version result;
		if (!parse(tag.substr(0, dot), result.first) || !parse(tag.substr(dot + 1), result.second))
			return {};
		return result;
	}

	inline std::string_view StringField(const rapidjson::Value& object, const char* key)
	{
		const auto it = object.FindMember(key);
		if (it == object.MemberEnd() || !it->value.IsString())
			return {};
		return {it->value.GetString(), it->value.GetStringLength()};
	}

	inline bool ParseDigest(std::string_view digest, std::array<uint8_t, 32>& bytes)
	{
		if (!digest.starts_with("sha256:") || digest.size() != 7 + 2 * bytes.size())
			return false;
		const char* pos = digest.data() + 7;
		for (auto& byte : bytes)
		{
			const auto [ptr, ec] = std::from_chars(pos, pos + 2, byte, 16);
			if (ec != std::errc{} || ptr != pos + 2)
				return false;
			pos += 2;
		}
		return true;
	}

	// GitHub lists releases by creation date. Compare versions numerically and only
	// consider matching Cortado assets, even if the repository has older Cemu tags.
	inline CheckResult SelectRelease(std::string_view json, Version current, bool allowPrereleases,
	                                std::string_view assetSuffix, Release& result)
	{
		rapidjson::Document releases;
		releases.Parse(json.data(), json.size());
		if (!releases.IsArray())
			return CheckResult::Invalid;

		auto status = CheckResult::Current;
		for (const auto& release : releases.GetArray())
		{
			if (!release.IsObject() ||
			    !release.HasMember("draft") || !release["draft"].IsFalse() ||
			    !release.HasMember("prerelease") || !release["prerelease"].IsBool() ||
			    (!allowPrereleases && release["prerelease"].GetBool()) ||
			    !release.HasMember("assets") || !release["assets"].IsArray())
				continue;

			const auto tag = StringField(release, "tag_name");
			const auto version = ParseTag(tag);
			if (!version || *version <= current)
				continue;
			const std::string number(tag.substr(1));
			const std::string name = "cortado-" + number + std::string(assetSuffix);
			for (const auto& asset : release["assets"].GetArray())
			{
				if (!asset.IsObject() || StringField(asset, "name") != name)
					continue;

				current = *version;
				status = CheckResult::Invalid;
				// Derive the URL from the configured repository. Never install an
				// arbitrary download URL or fall back to an unchecked asset.
				const std::string url = CORTADO_URL "/releases/download/v" + number + "/" + name;
				if (StringField(asset, "browser_download_url") != url ||
				    StringField(asset, "state") != "uploaded" ||
				    !asset.HasMember("size") || !asset["size"].IsUint64() ||
				    !asset["size"].GetUint64() || asset["size"].GetUint64() > 512ULL * 1024 * 1024 ||
				    !ParseDigest(StringField(asset, "digest"), result.sha256))
					break;

				result.version = number;
				result.downloadUrl = url;
				result.changelogUrl = CORTADO_URL "/releases/tag/v" + number;
				result.size = asset["size"].GetUint64();
				status = CheckResult::Available;
				break;
			}
		}
		return status;
	}
}
