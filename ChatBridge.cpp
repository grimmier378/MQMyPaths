#include "ChatBridge.h"
#include "MyChatAPI.h"

#include <mq/Plugin.h>

namespace mypaths
{
    void Output(const std::string& line)
    {
        mqmychat::ChatAPI* chat = mqmychat::GetChatAPI();
        if (chat && chat->GetAPIVersion() >= mqmychat::MQMYCHAT_API_VERSION)
        {
            chat->Send("MyPaths", line);
        }
        else
        {
            WriteChatf("%s", line.c_str());
        }
    }
}
