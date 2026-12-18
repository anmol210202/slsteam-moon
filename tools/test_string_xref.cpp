// x86_64 StringXref locators: resolve the one function that loads the listed
// strings, verified on the test binary's own ELF image and .eh_frame_hdr.
// Build: make test-string-xref (links the whole object set).
#include "../src/globals.hpp"
#include "../src/log.hpp"
#include "../src/memhlp.hpp"
#include "../src/patterns.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

extern "C" char __executable_start;
extern "C" char _end;

static int g_failures = 0;
#define CHECK(cond, msg)                                               \
	do {                                                               \
		if (!(cond)) { std::printf("FAIL: %s\n", msg); ++g_failures; } \
		else         { std::printf("ok:   %s\n", msg); }               \
	} while (0)

namespace
{
__attribute__((noinline)) std::uintptr_t xrefTarget(int value)
{
	static const char first[] = "SLS_TEST_STRING_XREF_FIRST_7f3a";
	static const char second[] = "SLS_TEST_STRING_XREF_SECOND_b91c";
	return static_cast<std::uintptr_t>(value)
		+ reinterpret_cast<std::uintptr_t>(first)
		+ reinterpret_cast<std::uintptr_t>(second);
}
} // namespace

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	char home[] = "/tmp/test_string_xref_XXXXXX";
	if (!mkdtemp(home)) return 2;
	setenv("HOME", home, 1);
	setenv("XDG_CONFIG_HOME", home, 1);
	const std::string logPath = std::string(home) + "/test.log";
	g_pLog = std::unique_ptr<CLog>(new CLog(logPath.c_str()));

	g_modSteamClient.base = reinterpret_cast<lm_address_t>(&__executable_start);
	g_modSteamClient.end = reinterpret_cast<lm_address_t>(&_end);
	g_modSteamClient.size = g_modSteamClient.end - g_modSteamClient.base;

	const auto code = MemHlp::CodeSegments::read();
	static Pattern_t target("SLS::TestXrefTarget", "", MemHlp::SigFollowMode::None, nullptr,
	                        "Patterns::SLS::TestXrefTarget");
	target.xrefStrings = { "SLS_TEST_STRING_XREF_FIRST_7f3a",
	                       "SLS_TEST_STRING_XREF_SECOND_b91c" };
	CHECK(target.find(code), "string xref locator resolves on the test module");
	CHECK(target.address == reinterpret_cast<lm_address_t>(&xrefTarget),
	      "string xref resolves to the function entry that loads both strings");
	CHECK(target.matchAddress == LM_ADDRESS_BAD,
	      "string xref locator carries no byte-signature match address");

	static Pattern_t absent("SLS::TestXrefAbsent", "", MemHlp::SigFollowMode::None, nullptr,
	                        "Patterns::SLS::TestXrefAbsent");
	// Build the missing string at runtime so the literal itself is not present
	// in .rodata (otherwise the vector's constructor would be a lea reference).
	std::string missing = "SLS_TEST_STRING_XREF_MISSING_";
	missing += "5c2e";
	absent.xrefStrings = { missing };
	CHECK(!absent.find(code), "missing string xref resolves to no function");
	CHECK(absent.address == LM_ADDRESS_BAD, "missing string xref leaves address unset");

	if (g_failures == 0) std::printf("\nall string xref checks passed\n");
	else std::printf("\n%d string xref check(s) FAILED\n", g_failures);
	std::fflush(stdout);
	std::_Exit(g_failures == 0 ? 0 : 1);
}
