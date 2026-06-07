#include "MyPathsDatabase.h"

#include <mq/Plugin.h>
#include "mq/base/String.h"

#include <cstdio>
#include <unordered_map>

MyPathsDatabase::~MyPathsDatabase()
{
    Close();
}

bool MyPathsDatabase::Open(const std::string& dbPath)
{
    if (m_db)
    {
        Close();
    }

    int rc = sqlite3_open_v2(dbPath.c_str(), &m_db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (rc != SQLITE_OK)
    {
        WriteChatf("\ar[MyPaths]\ax Failed to open database: %s", sqlite3_errmsg(m_db));
        sqlite3_close(m_db);
        m_db = nullptr;
        return false;
    }

    ExecSQL("PRAGMA journal_mode=WAL");
    ExecSQL("PRAGMA busy_timeout=3000");

    return true;
}

void MyPathsDatabase::Close()
{
    if (m_db)
    {
        ExecSQL("PRAGMA wal_checkpoint");
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

void MyPathsDatabase::ExecSQL(const char* sql)
{
    if (!m_db)
    {
        return;
    }

    char* errMsg = nullptr;
    int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK)
    {
        WriteChatf("\ar[MyPaths]\ax SQL error: %s", errMsg ? errMsg : "unknown");
        if (errMsg)
        {
            sqlite3_free(errMsg);
        }
    }
}

bool MyPathsDatabase::ExecSQLChecked(const char* sql)
{
    if (!m_db)
    {
        return false;
    }

    char* errMsg = nullptr;
    int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK)
    {
        WriteChatf("\ar[MyPaths]\ax SQL error: %s", errMsg ? errMsg : "unknown");
        if (errMsg)
        {
            sqlite3_free(errMsg);
        }
        return false;
    }
    return true;
}

bool MyPathsDatabase::PrepareAndStep(const char* sql, sqlite3_stmt*& stmt)
{
    if (!m_db)
    {
        return false;
    }

    int rc = sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK)
    {
        WriteChatf("\ar[MyPaths]\ax Prepare failed: %s", sqlite3_errmsg(m_db));
        stmt = nullptr;
        return false;
    }
    return true;
}

int MyPathsDatabase::GetSchemaVersion()
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("SELECT version FROM schema_version WHERE id=1", stmt))
    {
        return 0;
    }

    int version = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        version = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);
    return version;
}

void MyPathsDatabase::SetSchemaVersion(int version)
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("UPDATE schema_version SET version=? WHERE id=1", stmt))
    {
        return;
    }

    sqlite3_bind_int(stmt, 1, version);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

bool MyPathsDatabase::TableExists(const char* table)
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?", stmt))
    {
        return false;
    }

    sqlite3_bind_text(stmt, 1, table, -1, SQLITE_TRANSIENT);
    bool exists = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);
    return exists;
}

bool MyPathsDatabase::TableHasColumn(const char* table, const char* column)
{
    std::string sql = fmt::format("PRAGMA table_info(\"{}\")", table);

    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep(sql.c_str(), stmt))
    {
        return false;
    }

    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        if (name && mq::ci_equals(name, column))
        {
            found = true;
            break;
        }
    }

    sqlite3_finalize(stmt);
    return found;
}

void MyPathsDatabase::MigratePathsTable()
{
    if (!TableExists("Paths_Table"))
    {
        ExecSQL(
            "CREATE TABLE Paths_Table ("
            "zone_name TEXT NOT NULL, path_name TEXT NOT NULL, "
            "step_number INTEGER NOT NULL, step_cmd TEXT, "
            "step_door INTEGER NOT NULL DEFAULT 0, step_door_rev INTEGER NOT NULL DEFAULT 0, "
            "loc_y REAL NOT NULL DEFAULT 0, loc_x REAL NOT NULL DEFAULT 0, loc_z REAL NOT NULL DEFAULT 0, "
            "step_delay INTEGER NOT NULL DEFAULT 0, "
            "id INTEGER PRIMARY KEY AUTOINCREMENT)"
        );
        return;
    }

    if (!TableHasColumn("Paths_Table", "step_loc"))
    {
        return;
    }

    if (!TableHasColumn("Paths_Table", "loc_y"))
    {
        ExecSQL("ALTER TABLE Paths_Table ADD COLUMN loc_y REAL NOT NULL DEFAULT 0");
        ExecSQL("ALTER TABLE Paths_Table ADD COLUMN loc_x REAL NOT NULL DEFAULT 0");
        ExecSQL("ALTER TABLE Paths_Table ADD COLUMN loc_z REAL NOT NULL DEFAULT 0");
    }

    if (!ExecSQLChecked("BEGIN TRANSACTION"))
    {
        return;
    }

    struct LocRow { int id; float y; float x; float z; };
    std::vector<LocRow> rows;

    sqlite3_stmt* sel = nullptr;
    if (PrepareAndStep("SELECT id, step_loc FROM Paths_Table", sel))
    {
        while (sqlite3_step(sel) == SQLITE_ROW)
        {
            LocRow row{};
            row.id = sqlite3_column_int(sel, 0);
            const char* loc = reinterpret_cast<const char*>(sqlite3_column_text(sel, 1));
            if (loc)
            {
                if (sscanf_s(loc, "%f,%f,%f", &row.y, &row.x, &row.z) != 3)
                {
                    WriteChatf("\ar[MyPaths]\ax Migration: malformed step_loc '%s', zeroing coordinates.", loc);
                    row.y = 0.0f;
                    row.x = 0.0f;
                    row.z = 0.0f;
                }
            }
            rows.push_back(row);
        }
        sqlite3_finalize(sel);
    }

    for (const LocRow& row : rows)
    {
        sqlite3_stmt* upd = nullptr;
        if (PrepareAndStep("UPDATE Paths_Table SET loc_y=?, loc_x=?, loc_z=? WHERE id=?", upd))
        {
            sqlite3_bind_double(upd, 1, row.y);
            sqlite3_bind_double(upd, 2, row.x);
            sqlite3_bind_double(upd, 3, row.z);
            sqlite3_bind_int(upd, 4, row.id);
            sqlite3_step(upd);
            sqlite3_finalize(upd);
        }
    }

    bool ok = ExecSQLChecked(
            "CREATE TABLE Paths_Table_new ("
            "zone_name TEXT NOT NULL, path_name TEXT NOT NULL, "
            "step_number INTEGER NOT NULL, step_cmd TEXT, "
            "step_door INTEGER NOT NULL DEFAULT 0, step_door_rev INTEGER NOT NULL DEFAULT 0, "
            "loc_y REAL NOT NULL DEFAULT 0, loc_x REAL NOT NULL DEFAULT 0, loc_z REAL NOT NULL DEFAULT 0, "
            "step_delay INTEGER NOT NULL DEFAULT 0, "
            "id INTEGER PRIMARY KEY AUTOINCREMENT)")
        && ExecSQLChecked(
            "INSERT INTO Paths_Table_new "
            "(zone_name, path_name, step_number, step_cmd, step_door, step_door_rev, loc_y, loc_x, loc_z, step_delay) "
            "SELECT zone_name, path_name, step_number, step_cmd, step_door, step_door_rev, loc_y, loc_x, loc_z, step_delay "
            "FROM Paths_Table")
        && ExecSQLChecked("DROP TABLE Paths_Table")
        && ExecSQLChecked("ALTER TABLE Paths_Table_new RENAME TO Paths_Table");

    if (!ok)
    {
        ExecSQL("ROLLBACK");
        WriteChatf("\ar[MyPaths]\ax Path migration failed; original table left intact.");
        return;
    }

    ExecSQL("COMMIT");

    WriteChatf("\ag[MyPaths]\ax Migrated waypoint locations to separate Y/X/Z columns.");
}

void MyPathsDatabase::InitSchema()
{
    ExecSQL(
        "CREATE TABLE IF NOT EXISTS schema_version ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "version INTEGER NOT NULL DEFAULT 0)"
    );
    ExecSQL("INSERT OR IGNORE INTO schema_version (id, version) VALUES (1, 0)");

    MigratePathsTable();

    ExecSQL(
        "CREATE TABLE IF NOT EXISTS Settings_Table ("
        "server TEXT NOT NULL, character TEXT NOT NULL, "
        "name TEXT NOT NULL, type TEXT NOT NULL, value TEXT NOT NULL, "
        "PRIMARY KEY (server, character, name))"
    );

    ExecSQL(
        "CREATE TABLE IF NOT EXISTS Chains_Table ("
        "name TEXT NOT NULL, entry_index INTEGER NOT NULL, "
        "zone TEXT NOT NULL, path TEXT NOT NULL, type TEXT NOT NULL, "
        "PRIMARY KEY (name, entry_index))"
    );

    ExecSQL("CREATE INDEX IF NOT EXISTS idx_paths_zone_path ON Paths_Table(zone_name, path_name)");

    SetSchemaVersion(1);
}

void MyPathsDatabase::LoadAllPaths(ZonePathMap& outPaths)
{
    outPaths.clear();

    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep(
        "SELECT zone_name, path_name, step_number, step_cmd, step_door, step_door_rev, "
        "loc_y, loc_x, loc_z, step_delay FROM Paths_Table "
        "ORDER BY zone_name, path_name, step_number", stmt))
    {
        return;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        const char* zone = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        const char* path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        const char* cmd = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));

        Waypoint wp;
        wp.step = sqlite3_column_int(stmt, 2);
        wp.cmd = cmd ? cmd : "";
        wp.door = sqlite3_column_int(stmt, 4) != 0;
        wp.doorRev = sqlite3_column_int(stmt, 5) != 0;
        wp.y = static_cast<float>(sqlite3_column_double(stmt, 6));
        wp.x = static_cast<float>(sqlite3_column_double(stmt, 7));
        wp.z = static_cast<float>(sqlite3_column_double(stmt, 8));
        wp.delay = sqlite3_column_int(stmt, 9);

        outPaths[zone ? zone : ""][path ? path : ""].push_back(std::move(wp));
    }

    sqlite3_finalize(stmt);
}

void MyPathsDatabase::SavePath(const std::string& zone, const std::string& path, const WaypointList& waypoints)
{
    if (!ExecSQLChecked("BEGIN TRANSACTION"))
    {
        return;
    }

    sqlite3_stmt* del = nullptr;
    if (!PrepareAndStep("DELETE FROM Paths_Table WHERE zone_name=? AND path_name=?", del))
    {
        ExecSQL("ROLLBACK");
        return;
    }

    sqlite3_bind_text(del, 1, zone.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(del, 2, path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(del);
    sqlite3_finalize(del);

    for (const Waypoint& wp : waypoints)
    {
        sqlite3_stmt* ins = nullptr;
        if (!PrepareAndStep(
            "INSERT INTO Paths_Table "
            "(zone_name, path_name, step_number, step_cmd, step_door, step_door_rev, loc_y, loc_x, loc_z, step_delay) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)", ins))
        {
            ExecSQL("ROLLBACK");
            return;
        }

        sqlite3_bind_text(ins, 1, zone.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 2, path.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(ins, 3, wp.step);
        sqlite3_bind_text(ins, 4, wp.cmd.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(ins, 5, wp.door ? 1 : 0);
        sqlite3_bind_int(ins, 6, wp.doorRev ? 1 : 0);
        sqlite3_bind_double(ins, 7, wp.y);
        sqlite3_bind_double(ins, 8, wp.x);
        sqlite3_bind_double(ins, 9, wp.z);
        sqlite3_bind_int(ins, 10, wp.delay);
        sqlite3_step(ins);
        sqlite3_finalize(ins);
    }

    ExecSQL("COMMIT");
}

void MyPathsDatabase::DeletePath(const std::string& zone, const std::string& path)
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("DELETE FROM Paths_Table WHERE zone_name=? AND path_name=?", stmt))
    {
        return;
    }

    sqlite3_bind_text(stmt, 1, zone.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

void MyPathsDatabase::ClearWaypoints(const std::string& zone, const std::string& path)
{
    DeletePath(zone, path);
}

void MyPathsDatabase::LoadAllChains(std::map<std::string, ChainList>& outChains)
{
    outChains.clear();

    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep(
        "SELECT name, zone, path, type FROM Chains_Table ORDER BY name, entry_index", stmt))
    {
        return;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        const char* zone = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        const char* path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        const char* type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));

        ChainEntry entry;
        entry.zone = zone ? zone : "";
        entry.path = path ? path : "";
        entry.type = type ? type : "Normal";
        outChains[name ? name : ""].push_back(std::move(entry));
    }

    sqlite3_finalize(stmt);
}

void MyPathsDatabase::SaveChain(const std::string& name, const ChainList& entries)
{
    if (!ExecSQLChecked("BEGIN TRANSACTION"))
    {
        return;
    }

    sqlite3_stmt* del = nullptr;
    if (!PrepareAndStep("DELETE FROM Chains_Table WHERE name=?", del))
    {
        ExecSQL("ROLLBACK");
        return;
    }

    sqlite3_bind_text(del, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(del);
    sqlite3_finalize(del);

    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
    {
        const ChainEntry& e = entries[i];

        sqlite3_stmt* ins = nullptr;
        if (!PrepareAndStep(
            "INSERT INTO Chains_Table (name, entry_index, zone, path, type) VALUES (?, ?, ?, ?, ?)", ins))
        {
            ExecSQL("ROLLBACK");
            return;
        }

        sqlite3_bind_text(ins, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(ins, 2, i);
        sqlite3_bind_text(ins, 3, e.zone.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 4, e.path.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 5, e.type.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(ins);
        sqlite3_finalize(ins);
    }

    ExecSQL("COMMIT");
}

void MyPathsDatabase::DeleteSavedChain(const std::string& name)
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("DELETE FROM Chains_Table WHERE name=?", stmt))
    {
        return;
    }

    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

bool MyPathsDatabase::LoadSettings(const std::string& server, const std::string& character, MyPathsSettings& outSettings)
{
    sqlite3_stmt* stmt = nullptr;
    if (!PrepareAndStep("SELECT name, value FROM Settings_Table WHERE server=? AND character=?", stmt))
    {
        return false;
    }

    sqlite3_bind_text(stmt, 1, server.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, character.c_str(), -1, SQLITE_TRANSIENT);

    std::unordered_map<std::string, std::string> values;
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        const char* value = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        if (name && value)
        {
            values[name] = value;
        }
    }
    sqlite3_finalize(stmt);

    if (values.empty())
    {
        return false;
    }

    for (const SettingField& field : DescribeSettings(outSettings))
    {
        auto it = values.find(field.name);
        if (it == values.end())
        {
            continue;
        }

        const std::string& v = it->second;
        switch (field.type)
        {
        case SettingField::Bool:
            *static_cast<bool*>(field.ptr) = GetIntFromString(v, 0) != 0;
            break;
        case SettingField::Int:
            *static_cast<int*>(field.ptr) = GetIntFromString(v, 0);
            break;
        case SettingField::Float:
            *static_cast<float*>(field.ptr) = GetFloatFromString(v, 0.0f);
            break;
        case SettingField::String:
            *static_cast<std::string*>(field.ptr) = v;
            break;
        }
    }

    return true;
}

void MyPathsDatabase::SaveSettings(const std::string& server, const std::string& character, MyPathsSettings& settings)
{
    auto upsert = [&](const char* name, const char* type, const std::string& value) -> bool
    {
        sqlite3_stmt* stmt = nullptr;
        if (!PrepareAndStep(
            "INSERT OR REPLACE INTO Settings_Table (server, character, name, type, value) "
            "VALUES (?, ?, ?, ?, ?)", stmt))
        {
            return false;
        }

        sqlite3_bind_text(stmt, 1, server.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, character.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, type, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, value.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return true;
    };

    if (!ExecSQLChecked("BEGIN TRANSACTION"))
    {
        return;
    }

    for (const SettingField& field : DescribeSettings(settings))
    {
        bool ok = true;
        switch (field.type)
        {
        case SettingField::Bool:
            ok = upsert(field.name, "bool", *static_cast<bool*>(field.ptr) ? "1" : "0");
            break;
        case SettingField::Int:
            ok = upsert(field.name, "int", std::to_string(*static_cast<int*>(field.ptr)));
            break;
        case SettingField::Float:
            ok = upsert(field.name, "float", std::to_string(*static_cast<float*>(field.ptr)));
            break;
        case SettingField::String:
            ok = upsert(field.name, "string", *static_cast<std::string*>(field.ptr));
            break;
        }

        if (!ok)
        {
            ExecSQL("ROLLBACK");
            return;
        }
    }

    ExecSQL("COMMIT");
}

std::vector<SettingField> DescribeSettings(MyPathsSettings& s)
{
    using F = SettingField;
    return {
        { "Scale",              F::Float,  &s.scale },
        { "Locked",             F::Bool,   &s.locked },
        { "AutoSize",           F::Bool,   &s.autoSize },
        { "RecordDelay",        F::Int,    &s.recordDelay },
        { "RecordMinDist",      F::Int,    &s.recordMinDist },
        { "StopDistance",       F::Int,    &s.stopDistance },
        { "PauseStops",         F::Int,    &s.pauseStops },
        { "ShowMainWindow",     F::Bool,   &s.showMainWindow },
        { "ShowStatusWindow",   F::Bool,   &s.showStatusWindow },
        { "InterruptsOn",       F::Bool,   &s.interruptsOn },
        { "InterruptDelay",     F::Int,    &s.interruptDelay },
        { "InvisDelay",         F::Int,    &s.invisDelay },
        { "StopForCombat",      F::Bool,   &s.stopForCombat },
        { "StopForXtarget",     F::Bool,   &s.stopForXtarget },
        { "StopForCasting",     F::Bool,   &s.stopForCasting },
        { "StopForMez",         F::Bool,   &s.stopForMez },
        { "StopForRoot",        F::Bool,   &s.stopForRoot },
        { "StopForFear",        F::Bool,   &s.stopForFear },
        { "StopForCharm",       F::Bool,   &s.stopForCharm },
        { "StopForSitting",     F::Bool,   &s.stopForSitting },
        { "StopForLoot",        F::Bool,   &s.stopForLoot },
        { "StopForGM",          F::Bool,   &s.stopForGM },
        { "StopForInvis",       F::Bool,   &s.stopForInvis },
        { "StopForDblInvis",    F::Bool,   &s.stopForDblInvis },
        { "GroupWatch",         F::Bool,   &s.groupWatch },
        { "RaidWatch",          F::Bool,   &s.raidWatch },
        { "WatchType",          F::String, &s.watchType },
        { "WatchHealth",        F::Int,    &s.watchHealth },
        { "WatchMana",          F::Int,    &s.watchMana },
        { "RaidWatchHealth",    F::Int,    &s.raidWatchHealth },
        { "StopForGroupDist",   F::Bool,   &s.stopForGroupDist },
        { "GroupDist",          F::Int,    &s.groupDist },
        { "StopForRaidDist",    F::Bool,   &s.stopForRaidDist },
        { "RaidDist",           F::Int,    &s.raidDist },
        { "StopForPartyCorpse", F::Bool,   &s.stopForPartyCorpse },
        { "StopForRaidCorpse",  F::Bool,   &s.stopForRaidCorpse },
        { "CorpseDist",         F::Int,    &s.corpseDist },
    };
}
