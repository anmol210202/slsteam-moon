// Product-info responses for added apps are answered from the validated local
// cache pair, while Steam's outgoing request keeps those apps (stripping them
// starved the UpdatesJob). Covers metadata-only and full-data serving,
// unknown_appids conversion, changed pairs, missing pairs and runtime splices.
// Build: make test-pics-answer (links the whole object set).
#include "../src/config.hpp"
#include "../src/feats/appinfo_provision.hpp"
#include "../src/feats/appinfo_vdf.hpp"
#include "../src/feats/apps.hpp"
#include "../src/feats/cmrecv.hpp"
#include "../src/log.hpp"
#include "../src/sdk/CNetPacket.hpp"
#include "../src/sdk/steam.hpp"
#include "../src/sdk/protobufs/steammessages_clientserver_appinfo.pb.h"

#include "base64/base64.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

static int g_failures = 0;
#define CHECK(cond, msg)                                               \
	do {                                                               \
		if (!(cond)) { std::printf("FAIL: %s\n", msg); ++g_failures; } \
		else         { std::printf("ok:   %s\n", msg); }               \
	} while (0)

namespace
{

constexpr uint32_t kApp = 42;
constexpr uint32_t kOther = 50;
constexpr uint32_t kNoPair = 45;
constexpr uint32_t kRuntime = 46;

// A packet as Steam's send and receive hooks see it.
template <typename Message>
void fill(CNetPacket& packet, uint32_t eMsg, const CMsgProtoBufHeader& header,
          const Message& message)
{
	const auto headerSize = static_cast<uint32_t>(header.ByteSizeLong());
	const auto messageSize = static_cast<uint32_t>(message.ByteSizeLong());
	const auto size = static_cast<uint32_t>(sizeof(CNetPacketBody) + headerSize + messageSize);
	auto* bytes = static_cast<uint8_t*>(Steam::Plat_Alloc(static_cast<int>(size)));
	auto* body = reinterpret_cast<CNetPacketBody*>(bytes);
	body->type = static_cast<ENetPacket>(eMsg | CNetPacket::PROTOBUF_TYPE_MASK);
	body->headerSize = headerSize;
	header.SerializeToArray(bytes + sizeof(CNetPacketBody), static_cast<int>(headerSize));
	message.SerializeToArray(bytes + sizeof(CNetPacketBody) + headerSize,
	                         static_cast<int>(messageSize));
	packet.setBody(body);
	packet.setOriginalBody(body);
	packet.setSize(size);
	// The receive hook settles the field layout on the first live packet.
	CNetPacket::detectLayout(&packet);
}

CMsgClientPICSProductInfoRequest sendRequest(
	uint64_t job, bool metadataOnly, const std::vector<uint32_t>& appIds)
{
	CMsgProtoBufHeader requestHeader;
	requestHeader.set_jobid_source(job);
	CMsgClientPICSProductInfoRequest request;
	for (const uint32_t appId : appIds) request.add_apps()->set_appid(appId);
	request.set_meta_data_only(metadataOnly);
	CNetPacket out{};
	fill(out, k_EMsgClientPICSProductInfoRequest, requestHeader, request);
	Apps::sendMsg(&out);
	auto sent = out.deserializeBody<CMsgClientPICSProductInfoRequest>();
	out.free();
	return sent;
}

CMsgClientPICSProductInfoResponse dispatchResponse(
	uint64_t jobId, const CMsgClientPICSProductInfoResponse& response)
{
	CMsgProtoBufHeader responseHeader;
	responseHeader.set_jobid_target(jobId);
	CNetPacket in{};
	fill(in, k_EMsgClientPICSProductInfoResponse, responseHeader, response);
	CmRecv::dispatchNetPacket(&in);
	auto received = in.deserializeBody<CMsgClientPICSProductInfoResponse>();
	in.free();
	return received;
}

const CMsgClientPICSProductInfoResponse_AppInfo* entryFor(
	const CMsgClientPICSProductInfoResponse& response, uint32_t appId)
{
	for (const auto& app : response.apps())
		if (app.appid() == appId) return &app;
	return nullptr;
}

} // namespace

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	char home[] = "/tmp/test_pics_answer_XXXXXX";
	if (!mkdtemp(home)) return 2;
	setenv("HOME", home, 1);
	setenv("XDG_CONFIG_HOME", home, 1);
	const std::string logPath = std::string(home) + "/test.log";
	g_pLog = std::unique_ptr<CLog>(new CLog(logPath.c_str()));
	Steam::Plat_Alloc = [](int size) -> void* { return std::malloc(static_cast<std::size_t>(size)); };
	Steam::Plat_Free = [](void* memory) { std::free(memory); };

	const std::string cache = std::string(home) + "/SLSsteam/cache";
	std::filesystem::create_directories(cache);
	struct Pair
	{
		std::string sha;
		std::string wire;
	};
	// Writes a validated bin/yaml pair for appId and returns its SHA-1 and wire.
	const auto pairForApp = [&](uint32_t appId, const char* gid, uint32_t change) -> Pair
	{
		const std::string idStr = std::to_string(appId);
		const std::string depotStr = std::to_string(appId + 1);
		const std::string wire =
			"\"appinfo\"\n{\n\t\"appid\"\t\t\"" + idStr + "\"\n\t\"depots\"\n\t{\n\t\t\"" +
			depotStr + "\"\n\t\t{\n"
			"\t\t\t\"manifests\"\n\t\t\t{\n\t\t\t\t\"public\"\n\t\t\t\t{\n"
			"\t\t\t\t\t\"gid\"\t\t\"" + std::string(gid) + "\"\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n";
		std::uint8_t sha[20]{};
		AppInfoProvision::sha1Bytes(wire.data(), wire.size(), sha);
		const std::string shaBytes(reinterpret_cast<const char*>(sha), sizeof sha);
		std::ofstream(cache + "/picsbuffer_" + idStr + ".bin.tmp", std::ios::binary) << wire;
		std::filesystem::rename(cache + "/picsbuffer_" + idStr + ".bin.tmp",
		                        cache + "/picsbuffer_" + idStr + ".bin");
		std::ofstream(cache + "/picsbuffer_" + idStr + ".yaml.tmp")
			<< "appid: " << appId << "\nchange_number: " << change << "\nwire_size: " << wire.size()
			<< "\nsha_b64: " << base64::to_base64(shaBytes)
			<< "\nnormalized: true\nsynthetic: false\n";
		std::filesystem::rename(cache + "/picsbuffer_" + idStr + ".yaml.tmp",
		                        cache + "/picsbuffer_" + idStr + ".yaml");
		return {shaBytes, wire};
	};

	const Pair pair7 = pairForApp(kApp, "1234567890", 7);
	g_config.addedAppIds.set({kApp});
	g_config.managedAppIds.set({kApp});
	const std::string appinfo = std::string(home) + "/appinfo.vdf";
	{
		std::ofstream out(appinfo, std::ios::binary);
		const uint32_t magic = 0x07564429u, universe = 1, footer = 0, strings = 0;
		const int64_t tableOffset = 20;
		out.write(reinterpret_cast<const char*>(&magic), 4);
		out.write(reinterpret_cast<const char*>(&universe), 4);
		out.write(reinterpret_cast<const char*>(&tableOffset), 8);
		out.write(reinterpret_cast<const char*>(&footer), 4);
		out.write(reinterpret_cast<const char*>(&strings), 4);
		out.close();
		CHECK(AppInfoVdf::injectAllCached(appinfo) == 1, "the boot splice gives Steam app 42");
	}
	// A later refresh rewrites the pair; serving must use this changed pair.
	const Pair pair8 = pairForApp(kApp, "1234567891", 8);
	CHECK(AppInfoProvision::probeCache(kApp, AppInfoProvision::CacheProbeMode::BlockingValidate)
	          .readiness != AppInfoProvision::CacheReadiness::Invalid,
	      "app 42's rewritten pair is valid");

	// Added apps stay in Steam's outgoing product-info requests.
	{
		const auto sent = sendRequest(77, true, {kApp, kOther});
		CHECK(sent.apps_size() == 2 && sent.apps(0).appid() == kApp &&
		          sent.apps(1).appid() == kOther,
		      "the request keeps the app that has a local pair");
		const auto fullSent = sendRequest(78, false, {kApp, kOther});
		CHECK(fullSent.apps_size() == 2 && fullSent.apps(0).appid() == kApp &&
		          fullSent.apps(1).appid() == kOther,
		      "full-data requests keep the app too");
	}

	// Metadata-only answer with an empty row is filled from the changed pair.
	{
		CMsgClientPICSProductInfoResponse response;
		response.set_meta_data_only(true);
		response.add_apps()->set_appid(kApp);
		auto* other = response.add_apps();
		other->set_appid(kOther);
		other->set_change_number(3);
		other->set_sha(std::string(20, 'b'));
		const auto answered = dispatchResponse(77, response);
		const auto* entry = entryFor(answered, kApp);
		CHECK(entry && entry->change_number() == 8 && entry->sha() == pair8.sha &&
		          entry->buffer().empty() && !entry->missing_token() &&
		          !entry->only_public(),
		      "a metadata answer is served the validated pair's change and SHA");
		CHECK(entry && entry->sha() != pair7.sha,
		      "the served metadata follows the changed pair, not a stale entry");
		const auto* untouched = entryFor(answered, kOther);
		CHECK(untouched && untouched->change_number() == 3 &&
		          untouched->sha() == std::string(20, 'b'),
		      "other rows in the answer are left intact");
	}

	// Full-data answer gets both the pair's buffer and its metadata.
	{
		CMsgClientPICSProductInfoResponse response;
		response.set_meta_data_only(false);
		response.add_apps()->set_appid(kApp);
		response.add_apps()->set_appid(kOther);
		const auto answered = dispatchResponse(79, response);
		const auto* entry = entryFor(answered, kApp);
		CHECK(entry && entry->change_number() == 8 && entry->sha() == pair8.sha &&
		          entry->buffer() == pair8.wire,
		      "a full-data answer is served the pair's buffer, change and SHA");
	}

	// unknown_appids entries we hold locally become normal app rows; other
	// unknown apps and added apps without a valid local pair stay unknown.
	{
		g_config.addedAppIds.set({kApp, kNoPair});
		g_config.managedAppIds.set({kApp, kNoPair});
		CMsgClientPICSProductInfoResponse response;
		response.set_meta_data_only(true);
		response.add_unknown_appids(kApp);
		response.add_unknown_appids(kOther);
		response.add_unknown_appids(kNoPair);
		const auto answered = dispatchResponse(80, response);
		const auto* entry = entryFor(answered, kApp);
		CHECK(entry && entry->change_number() == 8 && entry->sha() == pair8.sha &&
		          entry->buffer().empty(),
		      "an unknown added app is converted and served in metadata mode");
		CHECK(entryFor(answered, kNoPair) == nullptr &&
		          entryFor(answered, kOther) == nullptr,
		      "unheld unknown apps are not invented as app rows");
		bool keptOther = false, keptNoPair = false, keptApp = false;
		for (int i = 0; i < answered.unknown_appids_size(); ++i)
		{
			const uint32_t id = answered.unknown_appids(i);
			if (id == kOther) keptOther = true;
			if (id == kNoPair) keptNoPair = true;
			if (id == kApp) keptApp = true;
		}
		CHECK(keptOther && keptNoPair && !keptApp,
		      "only the served app leaves unknown_appids");
		g_config.addedAppIds.set({kApp});
		g_config.managedAppIds.set({kApp});
	}

	// A live non-empty row is never overwritten by the local pair.
	{
		CMsgClientPICSProductInfoResponse response;
		response.set_meta_data_only(false);
		auto* app = response.add_apps();
		app->set_appid(kApp);
		app->set_change_number(99);
		app->set_sha(std::string(20, 'z'));
		app->set_buffer("live-buffer");
		const auto answered = dispatchResponse(81, response);
		const auto* entry = entryFor(answered, kApp);
		CHECK(entry && entry->change_number() == 99 &&
		          entry->sha() == std::string(20, 'z') &&
		          entry->buffer() == "live-buffer",
		      "a non-empty live response row is preserved");
	}

	// Runtime splice staging/commit still works alongside response serving and
	// serving follows the refreshed pair after the splice.
	{
		const Pair pair12 = pairForApp(kRuntime, "5234567890", 12);
		g_config.addedAppIds.set({kApp, kRuntime});
		g_config.managedAppIds.set({kApp, kRuntime});
		const bool spliced = AppInfoVdf::injectCachedApps(appinfo, {kRuntime}) == 1;
		const auto staged = AppInfoVdf::heldEntry(kRuntime);
		AppInfoVdf::commitLiveEntries({kRuntime});
		const auto live = AppInfoVdf::heldEntry(kRuntime);
		CHECK(spliced && staged && live && live->changeNumber == 12 &&
		          live->sha == pair12.sha &&
		          AppInfoVdf::hasSplicedEntry(kRuntime),
		      "a runtime splice stages and commits the pair for the app");
		const Pair pair13 = pairForApp(kRuntime, "5234567891", 13);
		CMsgClientPICSProductInfoResponse response;
		response.set_meta_data_only(true);
		response.add_apps()->set_appid(kRuntime);
		const auto answered = dispatchResponse(82, response);
		const auto* entry = entryFor(answered, kRuntime);
		CHECK(entry && entry->change_number() == 13 && entry->sha() == pair13.sha,
		      "response serving follows the pair after a runtime splice refresh");
	}

	if (g_failures == 0) std::printf("\nall pics answer checks passed\n");
	else std::printf("\n%d pics answer check(s) FAILED\n", g_failures);
	std::fflush(stdout);
	std::_Exit(g_failures == 0 ? 0 : 1);
}
