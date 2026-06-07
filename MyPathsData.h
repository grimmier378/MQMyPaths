#pragma once

#include <map>
#include <string>
#include <vector>

struct Waypoint
{
    int         step = 0;
    float       y = 0.0f;
    float       x = 0.0f;
    float       z = 0.0f;
    std::string cmd;
    bool        door = false;
    bool        doorRev = false;
    int         delay = 0;
};

using WaypointList = std::vector<Waypoint>;
using PathMap = std::map<std::string, WaypointList>;
using ZonePathMap = std::map<std::string, PathMap>;

struct ChainEntry
{
    std::string zone;
    std::string path;
    std::string type = "Normal";
};

using ChainList = std::vector<ChainEntry>;

enum class NavState
{
    Idle,
    NavStarting,
    NavToWp,
    ArrivedAtWp,
    WpPause,
    NextWp,
    Interrupted,
};

struct MyPathsSettings
{
    float scale = 1.0f;
    bool  locked = false;
    bool  autoSize = false;
    int   recordDelay = 5;
    int   recordMinDist = 25;
    int   stopDistance = 30;
    int   pauseStops = 1;
    bool  showMainWindow = false;
    bool  showStatusWindow = false;

    bool  interruptsOn = true;
    int   interruptDelay = 1;
    int   invisDelay = 3;

    bool  stopForCombat = true;
    bool  stopForXtarget = true;
    bool  stopForCasting = true;
    bool  stopForMez = true;
    bool  stopForRoot = true;
    bool  stopForFear = true;
    bool  stopForCharm = true;
    bool  stopForSitting = true;
    bool  stopForLoot = true;
    bool  stopForGM = true;
    bool  stopForInvis = false;
    bool  stopForDblInvis = false;

    bool        groupWatch = false;
    bool        raidWatch = false;
    std::string watchType = "None";
    int         watchHealth = 90;
    int         watchMana = 60;
    int         raidWatchHealth = 90;

    bool stopForGroupDist = false;
    int  groupDist = 100;
    bool stopForRaidDist = false;
    int  raidDist = 100;
    bool stopForPartyCorpse = true;
    bool stopForRaidCorpse = true;
    int  corpseDist = 100;
};

struct SettingField
{
    enum Type { Bool, Int, Float, String };

    const char* name;
    Type        type;
    void*       ptr;
};

std::vector<SettingField> DescribeSettings(MyPathsSettings& s);
