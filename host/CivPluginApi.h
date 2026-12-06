#pragma once

// The contract between the host and plugin DLLs. After a version's first release, structures here only grow at the
// end. CivApiVersion never changes.

#ifdef _UNICODE
#error Set your project's Character Set to Use Multi-Byte Character Set, as Bazaar's is.
#endif

#define CIV_HOST_API_MAJOR 0
#define CIV_HOST_API_MINOR 6
// The oldest release of this version that has everything this header has, such as 3 for 0.6.3. release.py raises it
// when a release adds to what plugins use.
#define CIV_HOST_API_RELEASE 0

#include <string.h>

#include <string>
#include <typeinfo>

class CvCity;
class CvPlayer;
class CvPlot;
class CvUnit;

// A plugin's record of one call of a hooked function, which each of its before-hooks and after-hooks on the function gets
// first. Every call has its own, so a record stays right when the function calls itself or runs on another thread.
struct CivHookCall
{
	// For an after-hook: a before-hook vetoed this call, so neither the function nor a replacement ran.
	bool vetoed;
	// 0 when the call starts. The plugin's before-hooks can leave a value here for its after-hooks; no other plugin sees it.
	void* note;
};

enum CivHookKind
{
	// Gets the plugin's CivHookCall, then the values the function is called with by reference, except those it takes as
	// const references, so a change reaches the before-hooks after it, the function and the after-hooks. Returning true
	// vetoes the call: the caller gets what the before-hooks left in the result, and the after-hooks still run. On a
	// function that returns a reference, Bazaar ignores a veto while the result is unset, and logs that once.
	CIV_HOOK_BEFORE = 0,
	// Gets the plugin's CivHookCall, read-only. Runs after the function, or after a veto, and may change the result.
	CIV_HOOK_AFTER = 1,
	// A replacement gets the original function as its first argument; calling it runs the engine's own version.
	CIV_HOOK_REPLACE = 2,
};

enum CivHookRegisterResult
{
	CIV_HOOK_OK = 0,
	CIV_HOOK_BAD_ID = 1, // an unknown hook id, no function given, or a published function's name missing or taken
	CIV_HOOK_BAD_KIND = 2,
	CIV_HOOK_REPLACE_TAKEN = 3,
	CIV_HOOK_NOT_ALLOWED = 4,
	CIV_HOOK_BAD_SETTING = 5, // the setting a hook names is not an on-or-off setting in the plugin's description
};

// Hand-placed hooks: spots inside engine functions, registered with RegisterHandHook. Each takes the function type named
// beside it, and plugins are called in load order. Ids only ever grow at the end. Later releases may also run a hook
// in more places, and pass popup types and reasons a plugin does not know yet, which it ignores.
enum CivHandHook
{
	// CivPlayerQueryFn: does a plugin play this player, rather than the person at the keyboard? Any yes wins.
	CIV_HAND_IS_PLUGIN_CONTROLLED_PLAYER = 0,
	// CivPlayerQueryFn: should this player's slot stay open now that they have been eliminated? Any yes wins.
	CIV_HAND_KEEP_DEAD_SLOT_OPEN = 1,
	// CivPopupRaisedFn: the game raised a popup for this player, or would have if they were at the keyboard.
	CIV_HAND_POPUP_RAISED = 2,
	// CivNotificationAddedFn: a notification was added to this player's list; lookupIndex is the number
	// CvNotifications::Dismiss and Activate take.
	CIV_HAND_NOTIFICATION_ADDED = 3,
	// CivDealResolvedFn: a proposed deal was accepted or turned down.
	CIV_HAND_DEAL_RESOLVED = 4,
	// CivUnitOrdersCancelledFn: the game cancelled a unit's orders, for one of the CivOrdersCancelledReason reasons.
	CIV_HAND_UNIT_ORDERS_CANCELLED = 5,
	// CivUnitReplacedFn: the game made a new unit in place of an old one, which may already be gone, such as for an
	// upgrade, a gift, a capture, a civilian handed back or a barbarian that changed sides. Values that carry over are
	// already copied.
	CIV_HAND_UNIT_REPLACED = 6,
	// CivCityReplacedFn: the game made a new city in place of an old one, which is already gone, such as for a capture,
	// a gift or a liberation. Values that carry over are already copied.
	CIV_HAND_CITY_REPLACED = 7,
	// Not a hook: one more than the last id this header knows.
	CIV_HAND_HOOK_COUNT,
};

enum CivOrdersCancelledReason
{
	CIV_ORDERS_PROMOTION_READY = 0,
	CIV_ORDERS_CANNOT_LAND = 1,
	CIV_ORDERS_NO_ROUTE_TO_BUILD = 2,
	CIV_ORDERS_ROUTE_BLOCKED = 3,
	CIV_ORDERS_NO_PATH = 4,
	// The way there now takes more than two turns longer than when the move began.
	CIV_ORDERS_PATH_LONGER = 5,
	CIV_ORDERS_DESTINATION_BLOCKED = 6,
};

typedef bool (*CivPlayerQueryFn)(int player);
// What the values mean depends on the popup; hand-placed-hooks.md lists them.
typedef void (*CivPopupRaisedFn)(int player, int popupType, int data1, int data2, int data3, bool option1, bool option2, const char* text);
typedef void (*CivNotificationAddedFn)(int player, int notificationType, const char* message, const char* summary, int x, int y, int data1, int data2,
	int lookupIndex);
typedef void (*CivDealResolvedFn)(int fromPlayer, int toPlayer, int actingPlayer, bool accepted, bool finalized);
typedef void (*CivUnitOrdersCancelledFn)(CvUnit* unit, int reason);
typedef void (*CivUnitReplacedFn)(int oldOwner, int oldUnit, CvUnit* newUnit);
typedef void (*CivCityReplacedFn)(int oldOwner, int oldCity, CvCity* newCity);

enum CivObjectKind
{
	CIV_ON_PLAYER = 0,
	CIV_ON_CITY = 1,
	CIV_ON_UNIT = 2,
	CIV_ON_PLOT = 3,
};

enum CivValueType
{
	CIV_VALUE_INT = 0,
	CIV_VALUE_INT64 = 1,
	CIV_VALUE_DOUBLE = 2,
	CIV_VALUE_TEXT = 3,
};

enum CivValueFlags
{
	// Other plugins, and Lua, can read it; only its own plugin can change it.
	CIV_VALUE_PUBLISHED = 1,
	// Copied to the new object when the game replaces one; see CIV_HAND_UNIT_REPLACED and CIV_HAND_CITY_REPLACED.
	CIV_VALUE_CARRIES_OVER = 2,
};

struct lua_State;
typedef int (*CivLuaFunction)(lua_State* L);

typedef void (*CivSaveDataFn)(void* saving);
typedef void (*CivLoadDataFn)(const void* data, int size);
typedef void (*CivFunctionRunner)(void* fn, void* args);

struct CivHostInfo
{
	int pluginIndex;
	// Only from CivPluginEntry. fn must have the exact type CivHooks.h gives the hook point for that kind; the typed
	// CivRegisterBefore, CivRegisterAfter and CivRegisterReplace below make the compiler check it. setting, or null, names
	// an on-or-off setting of this plugin: while it is off, Bazaar does not add the hook and gives back CIV_HOOK_OK. When the
	// hook replaces a function that a plugin above this one replaces too, or that this plugin also replaces with no setting
	// or with another setting, Bazaar switches the setting off and runs CivPluginEntry again.
	int (*RegisterHook)(int pluginIndex, int hookId, int kind, void* fn, const char* setting);
	void (*Log)(int pluginIndex, const char* message);
	int (*RegisterHandHook)(int pluginIndex, int handHook, void* fn, const char* setting);
	// Pushes exactly one value onto L's stack: fn as a Lua function that runs inside Bazaar's crash guard. Once the
	// plugin is off, or unloaded, calling it raises a Lua error instead.
	void (*PushLuaFunction)(int pluginIndex, lua_State* L, CivLuaFunction fn);
	// Only from CivPluginEntry, once. save runs at every save, one of them on another thread, so it must not use Lua. load
	// runs whenever a game starts or a save loads, with data null when there is none, and replaces what the plugin held.
	int (*RegisterSaveData)(int pluginIndex, CivSaveDataFn save, CivLoadDataFn load);
	// Only inside the plugin's save function, with the saving it was given; each call adds to the data.
	void (*WriteSaveData)(void* saving, const void* data, int size);
	// Only from CivPluginEntry, with a name no other value of this plugin has. The value's number, which works once the
	// entry function has returned, or -1 when it was refused; Bazaar.log says why. start points at the starting value in
	// the value's type, or is the text itself; null starts it at zero or empty. The CivValue class below does this for you.
	int (*DeclareValue)(int pluginIndex, int objectKind, int valueType, const char* name, int flags, const void* start);
	// Another plugin's published value, or -1 when it has none of that name, or it is on another kind of object or of
	// another type, or that plugin is not loaded. In CivPluginEntry, only the values of the plugins above this one can be
	// found; from CivPluginAllLoaded on, those of every loaded plugin.
	int (*FindValue)(int pluginIndex, const char* modId, const char* pluginId, const char* name, int objectKind, int valueType);
	// A value never set, or read on a null object, reads as its starting value. A value of the wrong type, or another
	// plugin's private one, reads as zero or empty. Only the plugin that declared a value can set it, and not on a null
	// object; Set gives back false when it did not.
	int (*GetIntValue)(int pluginIndex, int value, const void* object);
	bool (*SetIntValue)(int pluginIndex, int value, const void* object, int n);
	__int64 (*GetInt64Value)(int pluginIndex, int value, const void* object);
	bool (*SetInt64Value)(int pluginIndex, int value, const void* object, __int64 n);
	double (*GetDoubleValue)(int pluginIndex, int value, const void* object);
	bool (*SetDoubleValue)(int pluginIndex, int value, const void* object, double n);
	// Copies the text, cut short to fit, and gives back its full length, so a second call with a bigger buffer gets it all.
	int (*GetTextValue)(int pluginIndex, int value, const void* object, char* buffer, int size);
	bool (*SetTextValue)(int pluginIndex, int value, const void* object, const char* text);
	// Only from CivPluginEntry, with a name no other function this plugin publishes has; otherwise CIV_HOOK_NOT_ALLOWED or
	// CIV_HOOK_BAD_ID, and Bazaar.log says why. Lets other plugins call fn; signature names its type, so a plugin that
	// looks it up as a type of another name finds nothing. CivPublishFunction below does this for you.
	int (*PublishFunction)(int pluginIndex, const char* name, const char* signature, void* fn);
	// Another plugin's published function, or -1 when it has none of that name and signature, or that plugin is not
	// loaded. In CivPluginEntry, only the functions of the plugins above this one can be found; from CivPluginAllLoaded
	// on, those of every loaded plugin.
	int (*FindFunction)(int pluginIndex, const char* modId, const char* pluginId, const char* name, const char* signature);
	// Runs run(fn, args) inside Bazaar's crash guard, fn being the published function. False when function is -1, either
	// plugin is off or unloaded, or it crashed; a crash turns off the plugin whose function it is, not the caller. Plugins
	// unload from the bottom of the list up, so a shutdown function cannot call the plugins below it. The CivFunction
	// class below does this for you.
	bool (*CallFunction)(int pluginIndex, int function, CivFunctionRunner run, void* args);
	// The value of a setting of this plugin in this game: 0 or 1 for on or off, the number, or the place of the choice
	// among its choices, counting from 0. A plugin's settings do not change while it is loaded. False, with value left
	// as it was, when the plugin's description lists no setting of that name; Bazaar.log says so.
	bool (*GetSetting)(int pluginIndex, const char* name, int* value);
	// Whether that plugin runs in this game; modId "" means this plugin's own mod. In CivPluginEntry, only the plugins
	// above this one can be running.
	bool (*IsRunning)(int pluginIndex, const char* modId, const char* pluginId);
};

// Hook is a hook point from CivHooks.h, such as CivHooks::CvPlayer_GetScore. A hook whose type does not match fails to
// compile.
template<class Hook> int CivRegisterBefore(const CivHostInfo* host, typename Hook::Before hook, const char* setting = 0)
{
	return host->RegisterHook(host->pluginIndex, Hook::ID, CIV_HOOK_BEFORE, (void*)hook, setting);
}

template<class Hook> int CivRegisterAfter(const CivHostInfo* host, typename Hook::After hook, const char* setting = 0)
{
	return host->RegisterHook(host->pluginIndex, Hook::ID, CIV_HOOK_AFTER, (void*)hook, setting);
}

template<class Hook> int CivRegisterReplace(const CivHostInfo* host, typename Hook::Replace hook, const char* setting = 0)
{
	return host->RegisterHook(host->pluginIndex, Hook::ID, CIV_HOOK_REPLACE, (void*)hook, setting);
}

// 0 for a setting the plugin's description does not list.
inline int CivGetSetting(const CivHostInfo* host, const char* name)
{
	int value = 0;
	host->GetSetting(host->pluginIndex, name, &value);
	return value;
}

// Saves hold what these write, so how they lay out a number or a text never changes, not even in a new version of Bazaar.
class CivSaveWriter
{
public:
	CivSaveWriter(const CivHostInfo* host, void* saving) : m_host(host), m_saving(saving) {}

	void Write(const void* data, int size) { m_host->WriteSaveData(m_saving, data, size); }
	void WriteInt(int value) { Write(&value, sizeof(value)); }
	void WriteText(const std::string& text)
	{
		WriteInt((int)text.size());
		Write(text.data(), (int)text.size());
	}

private:
	const CivHostInfo* m_host;
	void* m_saving;
};

// Once the data runs out or a read fails, every later read gives back its fallback, so a newer plugin can read what an
// older one saved.
class CivSaveReader
{
public:
	CivSaveReader(const void* data, int size) : m_data(static_cast<const char*>(data)), m_left(data && size > 0 ? size : 0) {}

	bool Read(void* out, int size)
	{
		if (size < 0 || size > m_left)
		{
			m_left = 0;
			return false;
		}
		memcpy(out, m_data, size);
		m_data += size;
		m_left -= size;
		return true;
	}
	int ReadInt(int fallback)
	{
		int value;
		return Read(&value, sizeof(value)) ? value : fallback;
	}
	std::string ReadText(const std::string& fallback)
	{
		const int size = ReadInt(-1);
		if (size < 0 || size > m_left)
		{
			m_left = 0;
			return fallback;
		}
		const std::string text(m_data, size);
		m_data += size;
		m_left -= size;
		return text;
	}

private:
	const char* m_data;
	int m_left;
};

template<class Object> struct CivObjectKindOf;
template<> struct CivObjectKindOf<CvPlayer> { enum { Kind = CIV_ON_PLAYER }; };
template<> struct CivObjectKindOf<CvCity> { enum { Kind = CIV_ON_CITY }; };
template<> struct CivObjectKindOf<CvUnit> { enum { Kind = CIV_ON_UNIT }; };
template<> struct CivObjectKindOf<CvPlot> { enum { Kind = CIV_ON_PLOT }; };

// Each simple type is kept in one wide enough to hold all its values, so a value reads back exactly as it was set.
// The rest, enums included, are kept in an int.
template<class T> struct CivValueStorage { typedef int Stored; };
template<> struct CivValueStorage<unsigned int> { typedef __int64 Stored; };
template<> struct CivValueStorage<unsigned long> { typedef __int64 Stored; };
template<> struct CivValueStorage<__int64> { typedef __int64 Stored; };
template<> struct CivValueStorage<unsigned __int64> { typedef __int64 Stored; };
template<> struct CivValueStorage<float> { typedef double Stored; };
template<> struct CivValueStorage<double> { typedef double Stored; };
template<> struct CivValueStorage<long double> { typedef double Stored; };
template<> struct CivValueStorage<std::string> { typedef std::string Stored; };

template<class Stored> struct CivStoredValue;
template<> struct CivStoredValue<int>
{
	enum { Type = CIV_VALUE_INT };
	static const void* Start(const int& n) { return &n; }
	static int Get(const CivHostInfo* host, int value, const void* object) { return host->GetIntValue(host->pluginIndex, value, object); }
	static bool Set(const CivHostInfo* host, int value, const void* object, int n) { return host->SetIntValue(host->pluginIndex, value, object, n); }
};
template<> struct CivStoredValue<__int64>
{
	enum { Type = CIV_VALUE_INT64 };
	static const void* Start(const __int64& n) { return &n; }
	static __int64 Get(const CivHostInfo* host, int value, const void* object) { return host->GetInt64Value(host->pluginIndex, value, object); }
	static bool Set(const CivHostInfo* host, int value, const void* object, __int64 n) { return host->SetInt64Value(host->pluginIndex, value, object, n); }
};
template<> struct CivStoredValue<double>
{
	enum { Type = CIV_VALUE_DOUBLE };
	static const void* Start(const double& n) { return &n; }
	static double Get(const CivHostInfo* host, int value, const void* object) { return host->GetDoubleValue(host->pluginIndex, value, object); }
	static bool Set(const CivHostInfo* host, int value, const void* object, double n) { return host->SetDoubleValue(host->pluginIndex, value, object, n); }
};
template<> struct CivStoredValue<std::string>
{
	enum { Type = CIV_VALUE_TEXT };
	static const void* Start(const std::string& text) { return text.c_str(); }
	static std::string Get(const CivHostInfo* host, int value, const void* object)
	{
		char first[256];
		const int size = host->GetTextValue(host->pluginIndex, value, object, first, sizeof(first));
		if (size < (int)sizeof(first))
			return std::string(first, size);
		std::string text(size + 1, '\0');
		host->GetTextValue(host->pluginIndex, value, object, &text[0], size + 1);
		text.resize(size);
		return text;
	}
	static bool Set(const CivHostInfo* host, int value, const void* object, const std::string& text)
	{
		return host->SetTextValue(host->pluginIndex, value, object, text.c_str());
	}
};

template<class T, class Stored> T CivFromStored(const Stored& stored) { return static_cast<T>(stored); }
template<> inline bool CivFromStored<bool, int>(const int& stored) { return stored != 0; }

// A value on every object of a kind, such as CivValue<CvUnit, int> or CivValue<CvCity, std::string>: Declare it from
// CivPluginEntry, or Find another plugin's published one.
template<class Object, class T> class CivValue
{
	typedef typename CivValueStorage<T>::Stored Stored;
	typedef CivStoredValue<Stored> Calls;

public:
	CivValue() : m_host(0), m_value(-1) {}

	bool Declare(const CivHostInfo* host, const char* name, const T& start, int flags = 0)
	{
		m_host = host;
		const Stored stored = static_cast<Stored>(start);
		m_value = host->DeclareValue(host->pluginIndex, CivObjectKindOf<Object>::Kind, Calls::Type, name, flags, Calls::Start(stored));
		return m_value >= 0;
	}
	bool Find(const CivHostInfo* host, const char* modId, const char* pluginId, const char* name)
	{
		m_host = host;
		m_value = host->FindValue(host->pluginIndex, modId, pluginId, name, CivObjectKindOf<Object>::Kind, Calls::Type);
		return m_value >= 0;
	}
	T Get(const Object* object) const { return m_host ? CivFromStored<T, Stored>(Calls::Get(m_host, m_value, object)) : T(); }
	bool Set(const Object* object, const T& value) const { return m_host && Calls::Set(m_host, m_value, object, static_cast<Stored>(value)); }

private:
	const CivHostInfo* m_host;
	int m_value;
};

template<class F> int CivPublishFunction(const CivHostInfo* host, const char* name, F* fn)
{
	return host->PublishFunction(host->pluginIndex, name, typeid(F).name(), (void*)fn);
}

template<class R> struct CivFunctionResult
{
	CivFunctionResult() : value() {}
	R Get() const { return value; }
	template<class F, class A> void Run0(F f, A&) { value = f(); }
	template<class F, class A> void Run1(F f, A& a) { value = f(a.a1); }
	template<class F, class A> void Run2(F f, A& a) { value = f(a.a1, a.a2); }
	template<class F, class A> void Run3(F f, A& a) { value = f(a.a1, a.a2, a.a3); }
	template<class F, class A> void Run4(F f, A& a) { value = f(a.a1, a.a2, a.a3, a.a4); }

	R value;
};
template<> struct CivFunctionResult<void>
{
	void Get() const {}
	template<class F, class A> void Run0(F f, A&) { f(); }
	template<class F, class A> void Run1(F f, A& a) { f(a.a1); }
	template<class F, class A> void Run2(F f, A& a) { f(a.a1, a.a2); }
	template<class F, class A> void Run3(F f, A& a) { f(a.a1, a.a2, a.a3); }
	template<class F, class A> void Run4(F f, A& a) { f(a.a1, a.a2, a.a3, a.a4); }
};

template<class F> class CivFunctionBase
{
public:
	CivFunctionBase() : m_host(0), m_function(-1) {}

	bool Find(const CivHostInfo* host, const char* modId, const char* pluginId, const char* name)
	{
		m_host = host;
		m_function = host->FindFunction(host->pluginIndex, modId, pluginId, name, typeid(F).name());
		return m_function >= 0;
	}

protected:
	void Invoke(CivFunctionRunner run, void* args, bool* called) const
	{
		const bool ran = m_host && m_host->CallFunction(m_host->pluginIndex, m_function, run, args);
		if (called)
			*called = ran;
	}

private:
	const CivHostInfo* m_host;
	int m_function;
};

// Another plugin's published function with up to four parameters, such as CivFunction<int (int)>: Find it, then Call
// it. Types match by name, so both plugins must share the definition of any type of their own. A call that could not
// run returns the result type's default, and sets called to false when given.
template<class F> class CivFunction;

template<class R> class CivFunction<R()> : public CivFunctionBase<R()>
{
	struct Args
	{
		CivFunctionResult<R> result;
	};
	static void Run(void* fn, void* p) { Args& a = *static_cast<Args*>(p); a.result.Run0(reinterpret_cast<R (*)()>(fn), a); }

public:
	R Call(bool* called = 0) const
	{
		Args a;
		this->Invoke(&Run, &a, called);
		return a.result.Get();
	}
};

template<class R, class A1> class CivFunction<R(A1)> : public CivFunctionBase<R(A1)>
{
	struct Args
	{
		Args(A1 v1) : a1(v1) {}
		A1 a1;
		CivFunctionResult<R> result;
	};
	static void Run(void* fn, void* p) { Args& a = *static_cast<Args*>(p); a.result.Run1(reinterpret_cast<R (*)(A1)>(fn), a); }

public:
	R Call(A1 a1, bool* called = 0) const
	{
		Args a(a1);
		this->Invoke(&Run, &a, called);
		return a.result.Get();
	}
};

template<class R, class A1, class A2> class CivFunction<R(A1, A2)> : public CivFunctionBase<R(A1, A2)>
{
	struct Args
	{
		Args(A1 v1, A2 v2) : a1(v1), a2(v2) {}
		A1 a1;
		A2 a2;
		CivFunctionResult<R> result;
	};
	static void Run(void* fn, void* p) { Args& a = *static_cast<Args*>(p); a.result.Run2(reinterpret_cast<R (*)(A1, A2)>(fn), a); }

public:
	R Call(A1 a1, A2 a2, bool* called = 0) const
	{
		Args a(a1, a2);
		this->Invoke(&Run, &a, called);
		return a.result.Get();
	}
};

template<class R, class A1, class A2, class A3> class CivFunction<R(A1, A2, A3)> : public CivFunctionBase<R(A1, A2, A3)>
{
	struct Args
	{
		Args(A1 v1, A2 v2, A3 v3) : a1(v1), a2(v2), a3(v3) {}
		A1 a1;
		A2 a2;
		A3 a3;
		CivFunctionResult<R> result;
	};
	static void Run(void* fn, void* p) { Args& a = *static_cast<Args*>(p); a.result.Run3(reinterpret_cast<R (*)(A1, A2, A3)>(fn), a); }

public:
	R Call(A1 a1, A2 a2, A3 a3, bool* called = 0) const
	{
		Args a(a1, a2, a3);
		this->Invoke(&Run, &a, called);
		return a.result.Get();
	}
};

template<class R, class A1, class A2, class A3, class A4> class CivFunction<R(A1, A2, A3, A4)> : public CivFunctionBase<R(A1, A2, A3, A4)>
{
	struct Args
	{
		Args(A1 v1, A2 v2, A3 v3, A4 v4) : a1(v1), a2(v2), a3(v3), a4(v4) {}
		A1 a1;
		A2 a2;
		A3 a3;
		A4 a4;
		CivFunctionResult<R> result;
	};
	static void Run(void* fn, void* p) { Args& a = *static_cast<Args*>(p); a.result.Run4(reinterpret_cast<R (*)(A1, A2, A3, A4)>(fn), a); }

public:
	R Call(A1 a1, A2 a2, A3 a3, A4 a4, bool* called = 0) const
	{
		Args a(a1, a2, a3, a4);
		this->Invoke(&Run, &a, called);
		return a.result.Get();
	}
};

// Never changes, nor does its export name, and holds no pointers: every Bazaar reads it from plugin files of every
// version without loading them.
struct CivApiVersion
{
	int major;
	int minor;
};

// Bazaar reads this before anything else in a plugin's file, and refuses a plugin built for another version of Bazaar or
// for a later release of this one. The release is a second export so that CivApiVersion never changes; a plugin
// without it counts as built for the version's first release. CIV_PLUGIN_DESCRIPTION exports both.
#define CIV_PLUGIN_API_VERSION_NAME "CivPluginApiVersion"
#define CIV_PLUGIN_API_RELEASE_NAME "CivPluginApiRelease"
#define CIV_PLUGIN_EXPORT_API_VERSION \
	extern "C" __declspec(dllexport) const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR}; \
	extern "C" __declspec(dllexport) const int CivPluginApiRelease = CIV_HOST_API_RELEASE

// One record per line, its kind first and then at least one field, split by tabs. Bazaar skips a kind it doesn't know,
// so a later release of this version can add kinds.
#define CIV_PLUGIN_DESCRIPTION_NAME "CivPluginDescription"
#define CIV_PLUGIN_DESCRIPTION_TEXT(id, name, version) "id\t" id "\nname\t" name "\nversion\t" version "\n"

// Write CIV_PLUGIN_DESCRIPTION once, outside any function, in one of your plugin's .cpp files, with any records after it,
// one per line, and one semicolon after the last:
//   CIV_PLUGIN_DESCRIPTION("units", "My Port: Units", "1.2")
//       CIV_DEPENDS_ON("", "core")
//       CIV_FIRES_EVENT("MyPortUnitPromoted");
// Bazaar reads it from the plugin's file before running any of the plugin's code. The first argument is the plugin's
// ID: Bazaar knows a plugin by its mod's ID and this ID, so each plugin of a mod needs its own, and changing it loses
// the plugin's data in existing saves. No argument may hold a tab or a line break.
#define CIV_PLUGIN_DESCRIPTION(id, name, version) \
	CIV_PLUGIN_EXPORT_API_VERSION; \
	extern "C" __declspec(dllexport) const char CivPluginDescription[] = CIV_PLUGIN_DESCRIPTION_TEXT(id, name, version)

// The records name another plugin by its mod's ID, or "" for this plugin's own mod, and its plugin ID.
// Bazaar loads this plugin after that one, and refuses this one when that one isn't loaded.
#define CIV_DEPENDS_ON(modId, pluginId) "depends\t" modId "\t" pluginId "\n"
// Bazaar refuses whichever of the two loads second; either plugin may name the other.
#define CIV_CONFLICTS_WITH(modId, pluginId) "conflicts\t" modId "\t" pluginId "\n"
// Only this plugin's on-or-off setting conflicts with that plugin: Bazaar switches the setting off in any game that
// plugin is listed to load in, above or below this one.
#define CIV_CONFLICTS_WITH_SETTING(modId, pluginId, setting) "conflicts\t" modId "\t" pluginId "\t" setting "\n"
// A Lua event this plugin fires through GameEvents. One plugin owns each name, and the game's, VMC's and Bazaar's are reserved.
#define CIV_FIRES_EVENT(name) "event\t" name "\n"

// Settings the player chooses on the Plugins screen for each game; GetSetting reads them. A setting's name, made of
// letters, digits and underscores, is its own within this plugin, and saved games know the setting by it, so changing
// it loses the setting's value in existing saves. label is shown on the Plugins screen, and help as its tooltip.
// on is true or false; value, min and max are whole numbers written as digits, which may start with a minus sign.
#define CIV_SETTING_ON_OFF(name, label, on, help) "setting\t" name "\ton-off\t" label "\t" help "\t" CIV_DESCRIPTION_TEXT(on) "\n"
#define CIV_SETTING_NUMBER(name, label, value, min, max, help) \
	"setting\t" name "\tnumber\t" label "\t" help "\t" CIV_DESCRIPTION_TEXT(value) "\t" CIV_DESCRIPTION_TEXT(min) "\t" CIV_DESCRIPTION_TEXT(max) "\n"
// The choices are the CIV_CHOICE records that name this setting, in the order they are written, which is the order
// the Plugins screen lists them in and GetSetting counts them in. defaultChoice is the name of one of them.
#define CIV_SETTING_CHOICE(name, label, defaultChoice, help) "setting\t" name "\tchoice\t" label "\t" help "\t" defaultChoice "\n"
#define CIV_CHOICE(setting, choice, label) "choice\t" setting "\t" choice "\t" label "\n"
#define CIV_DESCRIPTION_TEXT(x) CIV_DESCRIPTION_TEXT_OF(x)
#define CIV_DESCRIPTION_TEXT_OF(x) #x

typedef bool (*CivPluginEntryFn)(const CivHostInfo* host);
typedef bool (*CivPluginAllLoadedFn)(const CivHostInfo* host);
typedef void (*CivPluginShutdownFn)();

// Bazaar may run it more than once in one load, unloading the plugin in between, when it switches a setting off. Only the
// last run counts, so call other plugins' functions that change what they hold from CivPluginAllLoaded.
#define CIV_PLUGIN_ENTRY_NAME "CivPluginEntry"
// Optional. Bazaar calls it in load order once every plugin's entry function has run, so Find also finds the plugins
// below this one; registering works only in CivPluginEntry. Returning false turns away the plugin, and the plugins that
// depend on it, as CivPluginEntry's false does.
#define CIV_PLUGIN_ALL_LOADED_NAME "CivPluginAllLoaded"
// Optional, for anything your plugin holds outside the host (threads, sockets, files); the host removes your hooks itself.
// If your plugin crashes or is refused after its entry function ran, it still needs to be shut down, so it needs to be able to shut down from a partially-loaded state.
// If one of your threads is still running inside your DLL after it returns, your DLL stays in memory until Civilization V restarts.
// Threads in other DLLs your plugin loaded are not checked, so stop them too.
#define CIV_PLUGIN_SHUTDOWN_NAME "CivPluginShutdown"
