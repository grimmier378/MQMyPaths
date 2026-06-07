#include "MyPathsEngine.h"

#include <mq/Plugin.h>
#include "mq/base/String.h"

#include <cstdlib>
#include <string>

std::string MyPathsEngine::EvalStr(const char* tlo) const
{
    char buffer[MAX_STRING] = {};
    strncpy_s(buffer, sizeof(buffer), tlo, _TRUNCATE);
    ParseMacroData(buffer, MAX_STRING);
    return std::string(buffer);
}

bool MyPathsEngine::EvalBool(const char* tlo) const
{
    std::string s = EvalStr(tlo);
    if (mq::ci_equals(s, "TRUE"))
    {
        return true;
    }
    if (s.empty() || mq::ci_equals(s, "FALSE") || mq::ci_equals(s, "NULL"))
    {
        return false;
    }
    return GetIntFromString(s, 0) != 0;
}

int MyPathsEngine::EvalInt(const char* tlo) const
{
    return GetIntFromString(EvalStr(tlo), 0);
}

int MyPathsEngine::CountHostileXTargets() const
{
    int slots = EvalInt("${Me.XTargetSlots}");
    int count = 0;

    for (int i = 1; i <= slots; ++i)
    {
        if (EvalInt(fmt::format("${{Me.XTarget[{}].ID}}", i).c_str()) <= 0)
        {
            continue;
        }

        std::string type = EvalStr(fmt::format("${{Me.XTarget[{}].Type}}", i).c_str());
        if (mq::ci_equals(type, "PC"))
        {
            continue;
        }

        std::string masterType = EvalStr(fmt::format("${{Me.XTarget[{}].Master.Type}}", i).c_str());
        if (mq::ci_equals(masterType, "PC"))
        {
            continue;
        }

        ++count;
    }

    return count;
}

InterruptResult MyPathsEngine::CheckInterrupts() const
{
    InterruptResult result;

    if (!pLocalPlayer)
    {
        return result;
    }

    const MyPathsSettings& s = settings;

    auto trip = [&](const char* reason, bool isInvis = false) -> InterruptResult
    {
        InterruptResult r;
        r.active = true;
        r.reason = reason;
        r.isInvis = isInvis;
        return r;
    };

    if (s.stopForLoot
        && (EvalBool("${Window[LootWnd].Open}") || EvalBool("${Window[AdvancedLootWnd].Open}")))
    {
        return trip("Looting");
    }

    if (s.stopForCombat && mq::ci_equals(EvalStr("${Me.CombatState}"), "COMBAT"))
    {
        return trip("Combat");
    }

    if (s.stopForXtarget && CountHostileXTargets() > 0)
    {
        return trip("XTarget");
    }

    if (s.stopForCasting
        && !mq::ci_equals(EvalStr("${Me.Class.ShortName}"), "BRD")
        && EvalBool("${Me.Casting.ID}"))
    {
        return trip("Casting");
    }

    if (s.stopForRoot && EvalBool("${Me.Rooted}"))
    {
        return trip("Rooted");
    }
    if (s.stopForFear && EvalBool("${Me.Feared}"))
    {
        return trip("Feared");
    }
    if (s.stopForMez && EvalBool("${Me.Mezzed}"))
    {
        return trip("Mezzed");
    }
    if (s.stopForCharm && EvalBool("${Me.Charmed}"))
    {
        return trip("Charmed");
    }

    if (s.stopForSitting && EvalBool("${Me.Sitting}"))
    {
        return trip("Sitting");
    }

    if (s.stopForInvis && !EvalBool("${Me.Invis}"))
    {
        return trip("Lost Invis", true);
    }
    if (s.stopForDblInvis && !(EvalBool("${Me.Invis[1]}") && EvalBool("${Me.Invis[2]}")))
    {
        return trip("Lost Double Invis", true);
    }

    if (s.stopForGM && EvalInt("${SpawnCount[gm]}") > 0)
    {
        return trip("GM Present");
    }

    if (s.stopForGroupDist)
    {
        int members = EvalInt("${Group.Members}");
        for (int i = 1; i <= members; ++i)
        {
            if (EvalInt(fmt::format("${{Group.Member[{}].Spawn.ID}}", i).c_str()) <= 0)
            {
                continue;
            }
            int dist = EvalInt(fmt::format("${{Group.Member[{}].Distance}}", i).c_str());
            if (dist > s.groupDist)
            {
                return trip("Group Distance");
            }
        }
    }

    if (s.stopForRaidDist)
    {
        int members = EvalInt("${Raid.Members}");
        for (int i = 1; i <= members; ++i)
        {
            if (EvalInt(fmt::format("${{Raid.Member[{}].Spawn.ID}}", i).c_str()) <= 0)
            {
                continue;
            }
            int dist = EvalInt(fmt::format("${{Raid.Member[{}].Spawn.Distance}}", i).c_str());
            if (dist > s.raidDist)
            {
                return trip("Raid Distance");
            }
        }
    }

    if (s.stopForPartyCorpse)
    {
        int members = EvalInt("${Group.Members}");
        for (int i = 1; i <= members; ++i)
        {
            std::string name = EvalStr(fmt::format("${{Group.Member[{}].Name}}", i).c_str());
            if (name.empty() || mq::ci_equals(name, "NULL"))
            {
                continue;
            }
            if (EvalInt(fmt::format("${{Spawn[={}'s corpse].ID}}", name).c_str()) > 0
                && EvalInt(fmt::format("${{Spawn[={}'s corpse].Distance}}", name).c_str()) <= s.corpseDist)
            {
                return trip("Party Corpse");
            }
        }
    }

    if (s.stopForRaidCorpse)
    {
        int members = EvalInt("${Raid.Members}");
        for (int i = 1; i <= members; ++i)
        {
            std::string name = EvalStr(fmt::format("${{Raid.Member[{}].Name}}", i).c_str());
            if (name.empty() || mq::ci_equals(name, "NULL"))
            {
                continue;
            }
            if (EvalInt(fmt::format("${{Spawn[={}'s corpse].ID}}", name).c_str()) > 0
                && EvalInt(fmt::format("${{Spawn[={}'s corpse].Distance}}", name).c_str()) <= s.corpseDist)
            {
                return trip("Raid Corpse");
            }
        }
    }

    if (s.groupWatch && !mq::ci_equals(s.watchType, "None"))
    {
        bool watchAll = mq::ci_equals(s.watchType, "All");
        bool watchHealer = mq::ci_equals(s.watchType, "Healer");
        bool watchSelf = mq::ci_equals(s.watchType, "Self");

        if (watchAll || watchSelf)
        {
            if (EvalInt("${Me.PctHPs}") < s.watchHealth)
            {
                return trip("Self HP Low");
            }
            if (EvalInt("${Me.MaxMana}") > 0 && EvalInt("${Me.PctMana}") < s.watchMana)
            {
                return trip("Self Mana Low");
            }
        }

        if (watchAll || watchHealer)
        {
            int members = EvalInt("${Group.Members}");
            for (int i = 1; i <= members; ++i)
            {
                if (watchHealer)
                {
                    std::string cls = EvalStr(fmt::format("${{Group.Member[{}].Class.ShortName}}", i).c_str());
                    if (!mq::ci_equals(cls, "CLR") && !mq::ci_equals(cls, "DRU") && !mq::ci_equals(cls, "SHM"))
                    {
                        continue;
                    }
                }

                if (EvalInt(fmt::format("${{Group.Member[{}].Spawn.ID}}", i).c_str()) <= 0)
                {
                    return trip("Group Member Not In Zone");
                }
                if (EvalInt(fmt::format("${{Group.Member[{}].PctHPs}}", i).c_str()) < s.watchHealth)
                {
                    return trip("Group Member HP Low");
                }
            }
        }
    }

    if (s.raidWatch)
    {
        int members = EvalInt("${Raid.Members}");
        for (int i = 1; i <= members; ++i)
        {
            if (EvalInt(fmt::format("${{Raid.Member[{}].Spawn.ID}}", i).c_str()) <= 0)
            {
                continue;
            }
            if (EvalInt(fmt::format("${{Raid.Member[{}].PctHPs}}", i).c_str()) < s.raidWatchHealth)
            {
                return trip("Raid Member HP Low");
            }
        }
    }

    return result;
}
