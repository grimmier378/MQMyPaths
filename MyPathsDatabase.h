#pragma once

#include "MyPathsData.h"
#include "sqlite3.h"

#include <string>

class MyPathsDatabase
{
public:
    MyPathsDatabase() = default;
    ~MyPathsDatabase();

    bool Open(const std::string& dbPath);
    void Close();
    void InitSchema();

    void LoadAllPaths(ZonePathMap& outPaths);
    void SavePath(const std::string& zone, const std::string& path, const WaypointList& waypoints);
    void DeletePath(const std::string& zone, const std::string& path);
    void ClearWaypoints(const std::string& zone, const std::string& path);

    void LoadAllChains(std::map<std::string, ChainList>& outChains);
    void SaveChain(const std::string& name, const ChainList& entries);
    void DeleteSavedChain(const std::string& name);

    bool LoadSettings(const std::string& server, const std::string& character, MyPathsSettings& outSettings);
    void SaveSettings(const std::string& server, const std::string& character, MyPathsSettings& settings);

private:
    void ExecSQL(const char* sql);
    bool ExecSQLChecked(const char* sql);
    bool PrepareAndStep(const char* sql, sqlite3_stmt*& stmt);
    int  GetSchemaVersion();
    void SetSchemaVersion(int version);

    bool TableExists(const char* table);
    bool TableHasColumn(const char* table, const char* column);
    void MigratePathsTable();

    sqlite3* m_db = nullptr;
};
