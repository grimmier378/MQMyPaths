//
// Nav_PluginAPI.h
//
// Vendored verbatim from brainiac/MQ2Nav (PluginAPI.h). MQMyPaths only needs this
// header to talk to a loaded MQ2Nav via GetPluginInterface("MQ2Nav"); there is no
// link dependency. Re-copy from upstream if the MQ2Nav interface changes.
//

#pragma once

#include <mq/Plugin.h>
#include <glm/vec3.hpp>

// Exports functions that can be used by other plugins to interface with MQ2Nav

#ifdef NAV_API_EXPORTS
#define NAV_API extern "C" __declspec(dllexport)
#define NAV_OBJECT __declspec(dllexport)
#else
#define NAV_API extern "C" __declspec(dllimport)
#define NAV_OBJECT __declspec(dllimport)
#endif

//----------------------------------------------------------------------------

namespace nav {

//----------------------------------------------------------------------------

// defines a type of destination that is being navigated to.
enum class DestinationType
{
	None,
	Location,
	Door,
	GroundItem,
	Spawn,
	Waypoint,
};

// defines the facing mode for the nav command.
enum class FacingType
{
	Forward,
	Backward,
};

// defines the options that can be used to create a navigation command.
struct NavigationOptions
{
	float distance = 0.f;
	bool lineOfSight = true;
	bool paused = false;
	bool track = true;
	FacingType facing = FacingType::Forward;

	spdlog::level::level_enum logLevel = spdlog::level::info;
};

struct NavCommandState
{
	std::string_view command;

	glm::vec3 destination;

	bool paused;

	DestinationType type;

	NavigationOptions options;

	std::string_view tag;
};

//----------------------------------------------------------------------------

enum class NavObserverEvent
{
	NavStarted,
	NavPauseChanged,
	NavCanceled,
	NavDestinationReached,
	NavFailed,
};

using fObserverCallback = void(*)(nav::NavObserverEvent eventType, const nav::NavCommandState& commandState, void* userData);

//----------------------------------------------------------------------------

class NavAPI : public mq::PluginInterface
{
public:
	virtual bool IsInitialized() = 0;

	virtual bool IsNavMeshLoaded() = 0;

	virtual bool IsNavPathActive() = 0;

	virtual bool IsNavPathPaused() = 0;

	virtual bool IsDestinationReachable(std::string_view destination) = 0;

	virtual float GetPathLength(std::string_view destination) = 0;

	virtual bool ExecuteNavCommand(std::string_view command) = 0;

	virtual const NavCommandState* GetNavCommandState() = 0;

	virtual int RegisterNavObserver(fObserverCallback callback, void* userData) = 0;

	virtual void UnregisterNavObserver(int observerId) = 0;
};

} // namespace nav
