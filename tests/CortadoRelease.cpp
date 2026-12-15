// Build with a C++20 compiler and the src and RapidJSON include directories.
#include "gui/wxgui/CortadoRelease.h"

#include <cassert>

using namespace Cortado;

static std::string Asset(std::string version, std::string suffix,
                         bool prerelease = false, bool draft = false)
{
	const auto name = "cortado-" + version + suffix;
	return R"({"tag_name":"v)" + version +
	       R"(","draft":)" + (draft ? "true" : "false") +
	       R"(,"prerelease":)" + (prerelease ? "true" : "false") +
	       R"(,"assets":[{"name":")" + name + R"(","state":"uploaded","size":123,)" +
	       R"("browser_download_url":")" CORTADO_URL "/releases/download/v" + version + "/" + name +
	       R"(","digest":"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}]})";
}

int main()
{
	constexpr auto windows = "-windows-x64.zip";
	constexpr auto appImage = "-x86_64.AppImage";
	constexpr auto archive = "-ubuntu-22.04-x64.zip";
	Release release;

	// An older feed or another fork must never supply binaries for ProjectBarista.
	static_assert(std::string_view(CORTADO_REPO) == "ProjectBarista/Cortado");
	for (auto suffix : {windows, appImage, archive})
	{
		auto migration = "[" + Asset("3.1", suffix) + "]";
		assert(SelectRelease(migration, {3, 0}, false, suffix, release) == CheckResult::Available);
		assert(release.downloadUrl == std::string("https://github.com/ProjectBarista/Cortado/releases/download/v3.1/cortado-3.1") + suffix);
		assert(release.changelogUrl == "https://github.com/ProjectBarista/Cortado/releases/tag/v3.1");
		assert(SelectRelease(migration, {3, 1}, false, suffix, release) == CheckResult::Current);
		migration.replace(migration.find(CORTADO_REPO), std::string_view(CORTADO_REPO).size(), "BetaZay/Cortado");
		assert(SelectRelease(migration, {3, 0}, false, suffix, release) == CheckResult::Invalid);
	}

	const auto stable = Asset("2.12", windows);
	const auto feed = "[" + Asset("2.13", windows, true) + "," + Asset("3.0", windows, false, true) +
	                  "," + stable + "," + Asset("2.9", windows) + "," + Asset("2.14", appImage) +
	                  "," + Asset("2.15", archive) + "," + Asset("2.16", "-windows-x64-installer.exe") + "]";

	assert(SelectRelease(feed, {2, 8}, false, windows, release) == CheckResult::Available);
	assert(release.version == "2.12" && release.size == 123);
	assert(release.downloadUrl == CORTADO_URL "/releases/download/v2.12/cortado-2.12-windows-x64.zip");
	assert(release.changelogUrl == CORTADO_URL "/releases/tag/v2.12");
	assert(release.sha256.front() == 0x01 && release.sha256.back() == 0xef);
	assert(SelectRelease(feed, {2, 12}, false, windows, release) == CheckResult::Current);
	assert(SelectRelease(feed, {2, 12}, true, windows, release) == CheckResult::Available);
	assert(release.version == "2.13");
	assert(SelectRelease(feed, {2, 12}, false, appImage, release) == CheckResult::Available);
	assert(release.version == "2.14");
	assert(SelectRelease(feed, {2, 12}, false, archive, release) == CheckResult::Available);
	assert(release.version == "2.15");
	assert(SelectRelease(feed, {3, 0}, true, archive, release) == CheckResult::Current);

	assert(SelectRelease("{}", {}, false, windows, release) == CheckResult::Invalid);
	assert(SelectRelease("[null,{}]", {}, false, windows, release) == CheckResult::Current);
	assert(!ParseTag("v2.13-beta") && !ParseTag("2.13") && !ParseTag("v2.13.1"));
	assert(!ParseTag("v02.13") && !ParseTag("v2.") && !ParseTag("v-1.0"));
	for (auto field : {"sha256:", "https://github.com", "uploaded", "123,"})
	{
		auto broken = stable;
		broken.replace(broken.find(field), 1, "x");
		assert(SelectRelease("[" + broken + "]", {2, 11}, false, windows, release) == CheckResult::Invalid);
	}

	auto old = stable;
	old.replace(old.find("cortado-"), 7, "cemu");
	assert(SelectRelease("[" + old + "]", {}, false, windows, release) == CheckResult::Current);
}
