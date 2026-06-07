#pragma once

#include <string>

class MyPathsEngine;

class MyPathsRenderer
{
public:
    void RenderMainWindow(MyPathsEngine& engine);
    void RenderStatusWindow(MyPathsEngine& engine);
    void RenderSettingsPanel(MyPathsEngine& engine);

private:
    void DrawPathTab(MyPathsEngine& engine);
    void DrawWaypointTab(MyPathsEngine& engine);
    void DrawNavControls(MyPathsEngine& engine);
    void DrawChainSection(MyPathsEngine& engine);
    void DrawWaypointTable(MyPathsEngine& engine);
    void DrawSettings(MyPathsEngine& engine);
    void DrawInterrupts(MyPathsEngine& engine);
    void DrawStatusContent(MyPathsEngine& engine);

    int  m_modeIdx = 0;
    bool m_startClosest = false;

    char m_newPathName[128] = {};
    char m_copyPathName[128] = {};
    char m_chainSaveName[128] = {};
    std::string m_selectedSavedChain;
};
