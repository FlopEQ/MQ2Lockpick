#include <mq/Plugin.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

PreSetup("MQ2Lockpick");
PLUGIN_VERSION(1.0);

namespace {
bool g_enabled = false;
int g_delayMs = 100;
float g_range = 18.0f;
std::string g_pickItem = "Lockpicks";
std::vector<int> g_doorIds;
uint64_t g_nextPulse = 0;
bool g_rangeWarningShown = false;
std::string g_loadedZone;
int g_lastPickLockSkill = -1;
constexpr const char* kPickLockSkillName = "Pick Lock";

void SaveSettings();
void Chat(const char* format, ...);
void PutLockpickAway();
void DisableBecauseDoorTooFar();

std::string Trim(std::string_view text)
{
	size_t first = 0;
	while (first < text.size() && std::isspace(static_cast<unsigned char>(text[first]))) ++first;

	size_t last = text.size();
	while (last > first && std::isspace(static_cast<unsigned char>(text[last - 1]))) --last;

	return std::string(text.substr(first, last - first));
}

std::string Lower(std::string_view text)
{
	std::string out(text);
	std::transform(out.begin(), out.end(), out.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return out;
}

bool ParseInt(std::string_view text, int& value)
{
	const char* begin = text.data();
	const char* end = begin + text.size();
	auto result = std::from_chars(begin, end, value);
	return result.ec == std::errc{} && result.ptr == end;
}

bool ParseFloat(std::string_view text, float& value)
{
	std::string copy(text);
	char* end = nullptr;
	value = std::strtof(copy.c_str(), &end);
	return end && *end == '\0';
}

std::string Data(std::string expression)
{
	char buffer[MAX_STRING] = {};
	strcpy_s(buffer, expression.c_str());
	ParseMacroData(buffer, MAX_STRING);
	return buffer;
}

int DataInt(const std::string& expression, int fallback = 0)
{
	int value = fallback;
	ParseInt(Trim(Data(expression)), value);
	return value;
}

float DataFloat(const std::string& expression, float fallback = 0.0f)
{
	float value = fallback;
	ParseFloat(Trim(Data(expression)), value);
	return value;
}

bool DataBool(const std::string& expression)
{
	const std::string value = Lower(Trim(Data(expression)));
	if (value.empty() || value == "false" || value == "null" || value == "0") return false;
	return true;
}

int PickLockSkill()
{
	return DataInt("${Me.Skill[" + std::string(kPickLockSkillName) + "]}");
}

int PickLockSkillCap()
{
	return DataInt("${Me.SkillCap[" + std::string(kPickLockSkillName) + "]}");
}

bool StopIfPickLockCapped()
{
	const int skill = PickLockSkill();
	const int cap = PickLockSkillCap();
	if (cap <= 0 || skill < cap) return false;

	g_enabled = false;
	SaveSettings();
	PutLockpickAway();
	WriteChatf("\arCongrats Locking is now max skill\ax");
	return true;
}

void ReportPickLockSkillUp()
{
	const int skill = PickLockSkill();
	if (skill <= 0) return;

	if (g_lastPickLockSkill < 0) {
		g_lastPickLockSkill = skill;
		return;
	}

	if (skill > g_lastPickLockSkill) {
		Chat("%s %d/%d", kPickLockSkillName, skill, PickLockSkillCap());
	}

	g_lastPickLockSkill = skill;
}

void Chat(const char* format, ...)
{
	char buffer[MAX_STRING] = {};
	va_list args;
	va_start(args, format);
	vsnprintf_s(buffer, _TRUNCATE, format, args);
	va_end(args);
	WriteChatf("\ay[MQ2Lockpick]\ax %s", buffer);
}

void DisableBecauseDoorTooFar()
{
	if (!g_rangeWarningShown) {
		WriteChatf("\arDoor is too far please move closer\ax");
		g_rangeWarningShown = true;
	}

	g_enabled = false;
	SaveSettings();
	PutLockpickAway();
}

void LoadDoorIdsForCurrentZone()
{
	char zone[MAX_STRING] = {};
	strcpy_s(zone, Data("${Zone.ShortName}").c_str());
	g_loadedZone = zone;

	char ids[MAX_STRING] = {};
	GetPrivateProfileString(zone, "DoorIDs", "", ids, MAX_STRING, INIFileName);
	g_doorIds.clear();

	std::string idList(ids);
	size_t start = 0;
	while (start < idList.size()) {
		size_t comma = idList.find(',', start);
		std::string token = Trim(idList.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
		int id = 0;
		if (!token.empty() && ParseInt(token, id)) g_doorIds.push_back(id);
		if (comma == std::string::npos) break;
		start = comma + 1;
	}
}

void LoadSettings()
{
	g_enabled = GetPrivateProfileBool("Settings", "Enabled", false, INIFileName);
	g_delayMs = GetPrivateProfileInt("Settings", "DelayMs", 100, INIFileName);
	if (g_delayMs < 50) g_delayMs = 50;
	g_range = static_cast<float>(GetPrivateProfileInt("Settings", "Range", 18, INIFileName));

	char item[MAX_STRING] = {};
	GetPrivateProfileString("Settings", "PickItem", "Lockpicks", item, MAX_STRING, INIFileName);
	g_pickItem = item;

	if (GetGameState() == GAMESTATE_INGAME) {
		LoadDoorIdsForCurrentZone();
	}
}

void SaveSettings()
{
	WritePrivateProfileString("Settings", "Enabled", g_enabled ? "1" : "0", INIFileName);
	WritePrivateProfileString("Settings", "DelayMs", std::to_string(g_delayMs).c_str(), INIFileName);
	WritePrivateProfileString("Settings", "Range", std::to_string(static_cast<int>(g_range)).c_str(), INIFileName);
	WritePrivateProfileString("Settings", "PickItem", g_pickItem.c_str(), INIFileName);
}

bool EnsureLockpickOnCursor()
{
	if (DataBool("${Cursor.ID}")) {
		const std::string cursorName = Lower(Data("${Cursor.Name}"));
		return cursorName.find(Lower(g_pickItem)) != std::string::npos;
	}

	if (!DataBool("${FindItem[" + g_pickItem + "].ID}")) {
		Chat("Could not find %s in inventory.", g_pickItem.c_str());
		return false;
	}

	DoCommandf("/itemnotify \"%s\" leftmouseup", g_pickItem.c_str());
	return DataBool("${Cursor.ID}");
}

void PutLockpickAway()
{
	if (!DataBool("${Cursor.ID}")) return;

	const std::string cursorName = Lower(Data("${Cursor.Name}"));
	if (cursorName.find(Lower(g_pickItem)) == std::string::npos) return;

	DoCommand("/autoinventory", false);
}

bool TargetDoorById(int id)
{
	DoCommandf("/squelch /doortarget id %d", id);
	const int targetedId = DataInt("${SwitchTarget.ID}");
	if (targetedId != id) return false;

	const float distance = DataFloat("${SwitchTarget.Distance3D}", 9999.0f);
	if (distance > g_range) {
		DisableBecauseDoorTooFar();
		return false;
	}

	return true;
}

bool TargetConfiguredDoor()
{
	int bestId = 0;
	float bestDistance = 9999.0f;

	for (const int id : g_doorIds) {
		if (!TargetDoorById(id)) continue;

		const float distance = DataFloat("${SwitchTarget.Distance3D}", 9999.0f);
		if (distance < bestDistance) {
			bestDistance = distance;
			bestId = id;
		}
	}

	return bestId != 0 && TargetDoorById(bestId);
}

bool TargetFallbackDoor()
{
	DoCommand("/squelch /doortarget", false);
	if (!DataBool("${SwitchTarget.ID}")) return false;

	const float distance = DataFloat("${SwitchTarget.Distance3D}", 9999.0f);
	if (distance > g_range) {
		DisableBecauseDoorTooFar();
		return false;
	}

	return true;
}

void TryPick()
{
	if (!g_enabled) return;
	if (GetGameState() != GAMESTATE_INGAME || !pLocalPlayer) return;
	ReportPickLockSkillUp();
	if (StopIfPickLockCapped()) return;

	const std::string zone = Data("${Zone.ShortName}");
	if (zone != g_loadedZone) {
		LoadDoorIdsForCurrentZone();
	}

	if (!EnsureLockpickOnCursor()) return;

	if (!TargetConfiguredDoor() && !TargetFallbackDoor()) return;

	DoCommand("/click left door", false);
}

void ShowHelp()
{
	Chat("/lockpick on|off|status|reload|now|range #|delay #|item \"name\"|adddoor #|addnearest|cleardoors");
}

void Command(PlayerClient* /*pChar*/, const char* line)
{
	std::string args = Trim(line ? line : "");
	std::string key = Lower(args.substr(0, args.find(' ')));
	std::string rest = Trim(args.size() > key.size() ? args.substr(key.size()) : "");

	if (key.empty() || key == "status") {
		Chat("Status: %s, range %.0f, delay %dms, item %s, configured doors %zu, %s %d/%d.",
			g_enabled ? "on" : "off", g_range, g_delayMs, g_pickItem.c_str(), g_doorIds.size(),
			kPickLockSkillName, PickLockSkill(), PickLockSkillCap());
		return;
	}

	if (key == "help") {
		ShowHelp();
	} else if (key == "on") {
		g_enabled = true;
		g_rangeWarningShown = false;
		SaveSettings();
		Chat("Enabled.");
	} else if (key == "off") {
		g_enabled = false;
		g_rangeWarningShown = false;
		SaveSettings();
		PutLockpickAway();
		Chat("Disabled.");
	} else if (key == "reload") {
		LoadSettings();
		Chat("Settings reloaded.");
	} else if (key == "now") {
		TryPick();
	} else if (key == "range") {
		float range = 0.0f;
		if (ParseFloat(rest, range) && range > 0.0f) {
			g_range = range;
			SaveSettings();
			Chat("Range set to %.0f.", g_range);
		} else {
			Chat("Usage: /lockpick range 18");
		}
	} else if (key == "delay") {
		int delay = 0;
		if (ParseInt(rest, delay) && delay >= 50) {
			g_delayMs = delay;
			SaveSettings();
			Chat("Delay set to %dms.", g_delayMs);
		} else {
			Chat("Usage: /lockpick delay 50");
		}
	} else if (key == "item") {
		if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') {
			rest = rest.substr(1, rest.size() - 2);
		}
		if (!rest.empty()) {
			g_pickItem = rest;
			SaveSettings();
			Chat("Pick item set to %s.", g_pickItem.c_str());
		} else {
			Chat("Usage: /lockpick item \"Lockpicks\"");
		}
	} else if (key == "adddoor") {
		int id = 0;
		if (ParseInt(rest, id) && id > 0) {
			char zone[MAX_STRING] = {};
			strcpy_s(zone, Data("${Zone.ShortName}").c_str());

			g_doorIds.push_back(id);
			std::string joined;
			for (size_t i = 0; i < g_doorIds.size(); ++i) {
				if (i) joined += ",";
				joined += std::to_string(g_doorIds[i]);
			}
			WritePrivateProfileString(zone, "DoorIDs", joined.c_str(), INIFileName);
			Chat("Added door %d for %s.", id, zone);
		} else {
			Chat("Usage: /doortarget, then /lockpick adddoor ${SwitchTarget.ID}");
		}
	} else if (key == "addnearest") {
		DoCommand("/squelch /doortarget", false);
		const int id = DataInt("${SwitchTarget.ID}");
		if (id > 0) {
			char zone[MAX_STRING] = {};
			strcpy_s(zone, Data("${Zone.ShortName}").c_str());

			if (std::find(g_doorIds.begin(), g_doorIds.end(), id) == g_doorIds.end()) {
				g_doorIds.push_back(id);
			}

			std::string joined;
			for (size_t i = 0; i < g_doorIds.size(); ++i) {
				if (i) joined += ",";
				joined += std::to_string(g_doorIds[i]);
			}

			WritePrivateProfileString(zone, "DoorIDs", joined.c_str(), INIFileName);
			Chat("Added nearest door %d for %s.", id, zone);
		} else {
			Chat("No nearby door found.");
		}
	} else if (key == "cleardoors") {
		char zone[MAX_STRING] = {};
		strcpy_s(zone, Data("${Zone.ShortName}").c_str());
		g_doorIds.clear();
		WritePrivateProfileString(zone, "DoorIDs", "", INIFileName);
		Chat("Cleared configured doors for %s.", zone);
	} else {
		ShowHelp();
	}
}
}

PLUGIN_API void InitializePlugin()
{
	LoadSettings();
	g_enabled = false;
	SaveSettings();
	AddCommand("/lockpick", Command);
	WriteChatf("\agMQ2Lockpick \arv1.0\ag Created by \a#66CCFFFlop\ax");
	Chat("Loaded. Use /lockpick help.");
}

PLUGIN_API void ShutdownPlugin()
{
	RemoveCommand("/lockpick");
}

PLUGIN_API void OnPulse()
{
	const uint64_t now = MQGetTickCount64();
	if (now < g_nextPulse) return;
	g_nextPulse = now + static_cast<uint64_t>(g_delayMs);
	TryPick();
}
