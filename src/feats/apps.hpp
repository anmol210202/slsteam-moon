#pragma once

#include "../mtvar.hpp"
#include "../sdk/types.hpp"

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

class CNetPacket;
class CSteamId;
class CMsgClientPICSProductInfoResponse;

template<typename T> class CUtlVector;

struct AppOwnershipInfo_t;
struct AppStateInfo_t;
struct DepotInfo_t;

namespace Apps
{
	extern bool applistRequested;
	// Written by the config-store detour, read by the presence sender.
	extern MTVariable<std::unordered_set<uint32_t>> privateApps;

	// Pending license changes tracked across config reloads so that
	// Apps::runIPCFrame can post AppLicensesChanged_t callbacks for them.
	extern std::mutex pendingLicenseChangesMutex;
	extern std::unordered_set<uint32_t> pendingLicenseChanges;

	bool unlockApp(uint32_t appId, AppOwnershipInfo_t* info, const CSteamId& ownerId);
	bool unlockApp(uint32_t appId, AppOwnershipInfo_t* info);

	void buildDepotDependency(uint32_t appId, CUtlVector<DepotInfo_t>* depots, CUtlVector<DepotInfo_t>* sharedDepots);
	bool checkAppOwnership(uint32_t appId, AppOwnershipInfo_t* info);
	void getAppStateInfo(uint32_t appId, AppStateInfo_t* info);
	void runIPCFrame();
	void postAppLicensesChanged(const std::unordered_set<uint32_t>& apps);
	// Called when a PICS product-info response arrives: any added apps that
	// were awaiting their refresh get an AppLicensesChanged_t callback so
	// SteamUI re-runs its ownership/library scan.
	void parseProductInfoFromResponse(CMsgClientPICSProductInfoResponse* msg);
	void setLegacyCDKey(uint32_t appId, const char* currentKey = nullptr);
	// The generated key for an app without a configured one: 4 * 4 A-Z/0-9.
	std::string makeLegacyCDKey(uint32_t accountId, uint32_t appId);
	void getSubscribedApps(uint32_t* appList, uint32_t size, uint32_t& count);
	void spawnGame(const GameId_t* gameId, std::string& cmd, std::string& cmdline);

	// Publish the two independent sources behind the managed-DLC membership
	// query. Appinfo refreshes replace only discoveries; config reloads replace
	// only explicit DlcData entries.
	void setDiscoveredAppDlcIds(const std::vector<uint32_t>& dlcIds);
	void setConfiguredAppDlcIds(const std::vector<uint32_t>& dlcIds);
	bool isAddedAppDlcId(uint32_t appId);

	bool shouldDisableCloud(uint32_t appId);
	bool shouldDisableUpdates(uint32_t appId);

	void sendGamesPlayed(CNetPacket* packet);
	void sendPICSInfoRequest(CNetPacket* packet);
	void sendMsg(CNetPacket* packet);

	void setConfigStoreString(const char* key, const char* value);
};
