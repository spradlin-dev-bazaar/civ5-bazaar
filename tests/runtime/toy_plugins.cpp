// One source, built once per toy plugin with a TOY_* define.
#include "fake_engine.h"
#include "CivHooks.h"
#include "CivHostRuntime.h"
#include "toy_api.h"

#include <stddef.h>
#include <stdio.h>

#include <stdexcept>

// toy_ordinals exports only what its .def file lists, with ordinals out of name order.
#if defined(TOY_ORDINALS)
#define TOY_EXPORT extern "C"
#else
#define TOY_EXPORT extern "C" __declspec(dllexport)
#endif

TOY_EXPORT ToyBeforeCallsFn ToyBeforeCalls;
TOY_EXPORT ToyRegisterLateFn ToyRegisterLate;
TOY_EXPORT ToyRegisterHandLateFn ToyRegisterHandLate;
TOY_EXPORT ToyFaultOnShutdownFn ToyFaultOnShutdown;
TOY_EXPORT ToySetShutdownProbeFn ToySetShutdownProbe;
TOY_EXPORT ToyFillStringsFn ToyFillStrings;
TOY_EXPORT ToyReleaseStringsFn ToyReleaseStrings;
TOY_EXPORT ToySetHostCallFn ToySetHostCall;
TOY_EXPORT ToyHostCallResultFn ToyHostCallResult;
TOY_EXPORT ToyBreakOnNextCallFn ToyBreakOnNextCall;
TOY_EXPORT ToyVetoNameWithResultFn ToyVetoNameWithResult;
TOY_EXPORT ToyStartThreadFn ToyStartThread;
TOY_EXPORT ToyLeaveThreadRunningFn ToyLeaveThreadRunning;
TOY_EXPORT ToySetWaitFn ToySetWait;
TOY_EXPORT ToyExplodeLineFn ToyExplodeLine;
TOY_EXPORT ToySaveSetFn ToySaveSet;
TOY_EXPORT ToySaveValueFn ToySaveValue;
TOY_EXPORT ToySaveLoadsFn ToySaveLoads;
TOY_EXPORT ToySaveHadDataFn ToySaveHadData;
TOY_EXPORT ToySaveCrashNextFn ToySaveCrashNext;
TOY_EXPORT ToySaveRegisteredFn ToySaveRegistered;
TOY_EXPORT ToySaveWriteKeptFn ToySaveWriteKept;
TOY_EXPORT ToyValuesDeclaredFn ToyValuesDeclared;
TOY_EXPORT ToyValuesSetKillsFn ToyValuesSetKills;
TOY_EXPORT ToyValuesKillsFn ToyValuesKills;
TOY_EXPORT ToyValuesSetVeteranFn ToyValuesSetVeteran;
TOY_EXPORT ToyValuesVeteranFn ToyValuesVeteran;
TOY_EXPORT ToyValuesSetMoraleFn ToyValuesSetMorale;
TOY_EXPORT ToyValuesMoraleFn ToyValuesMorale;
TOY_EXPORT ToyValuesSetMottoFn ToyValuesSetMotto;
TOY_EXPORT ToyValuesMottoFn ToyValuesMotto;
TOY_EXPORT ToyValuesSetBigFn ToyValuesSetBig;
TOY_EXPORT ToyValuesBigFn ToyValuesBig;
TOY_EXPORT ToyValuesSetSpeedFn ToyValuesSetSpeed;
TOY_EXPORT ToyValuesSpeedFn ToyValuesSpeed;
TOY_EXPORT ToyValuesSetShortFn ToyValuesSetShort;
TOY_EXPORT ToyValuesShortFn ToyValuesShort;
TOY_EXPORT ToyValuesKillsWhenReplacedFn ToyValuesKillsWhenReplaced;
TOY_EXPORT ToyValuesSetWideFn ToyValuesSetWide;
TOY_EXPORT ToyValuesWideFn ToyValuesWide;
TOY_EXPORT ToyReaderFoundFn ToyReaderFound;
TOY_EXPORT ToyReaderKillsFn ToyReaderKills;
TOY_EXPORT ToyReaderSetKillsFn ToyReaderSetKills;
TOY_EXPORT ToyReaderMottoFn ToyReaderMotto;
TOY_EXPORT ToyReaderReadIntFn ToyReaderReadInt;
TOY_EXPORT ToyValuesPublishedFn ToyValuesPublished;
TOY_EXPORT ToyValuesPublishLateFn ToyValuesPublishLate;
TOY_EXPORT ToyReaderFunctionFoundFn ToyReaderFunctionFound;
TOY_EXPORT ToyReaderFindsFn ToyReaderFinds;
TOY_EXPORT ToyReaderDoubledFn ToyReaderDoubled;
TOY_EXPORT ToyReaderDigitsFn ToyReaderDigits;
TOY_EXPORT ToyReaderGreetFn ToyReaderGreet;
TOY_EXPORT ToyReaderCrashFn ToyReaderCrash;
TOY_EXPORT ToyReaderCallUnfoundFn ToyReaderCallUnfound;
TOY_EXPORT ToyReaderFindDoubledNowFn ToyReaderFindDoubledNow;
TOY_EXPORT ToyKeptCallerDoubledFn ToyKeptCallerDoubled;
TOY_EXPORT ToyAllLoadedResultFn ToyAllLoadedResult;
TOY_EXPORT ToyAllLoadedDoubledFn ToyAllLoadedDoubled;
TOY_EXPORT ToyAllLoadedFindsFn ToyAllLoadedFinds;

#if defined(TOY_NEWER) || defined(TOY_NEWER_IMPORTS)
TOY_EXPORT const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR + 1};
#elif defined(TOY_MAJOR)
TOY_EXPORT const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR + 1, 0};
#elif defined(TOY_OLDER)
TOY_EXPORT const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR - 1};
#elif defined(TOY_LATER_RELEASE)
TOY_EXPORT const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR};
TOY_EXPORT const int CivPluginApiRelease = CIV_HOST_API_RELEASE + 1;
#elif defined(TOY_ORDINALS)
TOY_EXPORT const CivApiVersion CivPluginApiVersion = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR};
#elif !defined(TOY_NO_VERSION) && !defined(TOY_BASIC)
CIV_PLUGIN_EXPORT_API_VERSION;
#endif

static const CivHostInfo* s_host = 0;
static int s_beforeCalls = 0;

// Most checks load the toys under one mod ID, so each toy's name doubles as a plugin ID that no other toy has.
#define TOY_DESCRIPTION(name) TOY_DESCRIPTION_ID(name, name)
#define TOY_DESCRIPTION_ID(id, name) TOY_EXPORT const char CivPluginDescription[] = CIV_PLUGIN_DESCRIPTION_TEXT(id, name, "1.0")

inline void* NoteOf(int value)
{
	return reinterpret_cast<void*>(static_cast<intptr_t>(value));
}

inline int NoteValue(const CivHookCall& call)
{
	return static_cast<int>(reinterpret_cast<intptr_t>(call.note));
}

static int Register(int hookId, int kind, void* fn)
{
	return s_host->RegisterHook(s_host->pluginIndex, hookId, kind, fn, 0);
}

static int RegisterHand(int handHook, void* fn)
{
	return s_host->RegisterHandHook(s_host->pluginIndex, handHook, fn, 0);
}

static bool SayYes(int)
{
	return true;
}

TOY_EXPORT int ToyBeforeCalls()
{
	return s_beforeCalls;
}

typedef void (*NotifyFn)(FakeUnit*, int);

static void ReplaceNothing(NotifyFn, FakeUnit*, int)
{
}

TOY_EXPORT int ToyRegisterLate()
{
	return CivRegisterReplace<CivHooks::FakeUnit_notify>(s_host, &ReplaceNothing);
}

TOY_EXPORT int ToyRegisterHandLate()
{
	return RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&SayYes);
}

static ToyActionFn* s_ownShutdown = 0;
static ToyActionFn* s_shutdownProbe = 0;
static bool s_faultOnShutdown = false;

TOY_EXPORT void ToySetShutdownProbe(ToyActionFn* probe)
{
	s_shutdownProbe = probe;
}

TOY_EXPORT void ToyFaultOnShutdown()
{
	s_faultOnShutdown = true;
}

#if !defined(TOY_NO_SHUTDOWN)
TOY_EXPORT void CivPluginShutdown()
{
	s_host->Log(s_host->pluginIndex, "shutting down");
	if (s_ownShutdown)
		s_ownShutdown();
	if (s_shutdownProbe)
		s_shutdownProbe();
	if (s_faultOnShutdown)
	{
		int* volatile nowhere = 0;
		*nowhere = 1;
	}
}
#endif

static void LogResult(const char* what, int result)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "%s %d", what, result);
	s_host->Log(s_host->pluginIndex, line);
}

#if defined(TOY_BASIC)

static bool BeforeAdd(CivHookCall&, const FakeUnit*, int& a, int&, int& result)
{
	++s_beforeCalls;
	s_host->Log(s_host->pluginIndex, "before add");
	if (a == 13)
	{
		result = -1;
		return true;
	}
	return false;
}

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 100;
}

static void ReplaceNotify(NotifyFn original, FakeUnit* self, int amount)
{
	original(self, amount);
	original(self, amount);
}

static void AfterName(const CivHookCall&, const FakeUnit*, const std::string*& result)
{
	static const std::string hooked("Hooked Warrior");
	result = &hooked;
}

CIV_PLUGIN_DESCRIPTION("Toy Basic", "Toy Basic", "1.0")
	CIV_FIRES_EVENT("ToyBasicFired");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_host->Log(s_host->pluginIndex, "starting");
	CivRegisterBefore<CivHooks::FakeUnit_add>(s_host, &BeforeAdd);
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	CivRegisterReplace<CivHooks::FakeUnit_notify>(s_host, &ReplaceNotify);
	CivRegisterAfter<CivHooks::FakeUnit_name>(s_host, &AfterName);
	return true;
}

TOY_EXPORT void ToyFillStrings(std::string& s, std::vector<std::string>& v)
{
	s = "Allocated inside the plugin, and long enough that it cannot use the small-string buffer.";
	v.push_back("one");
	v.push_back(std::string(300, 'x'));
}

TOY_EXPORT void ToyReleaseStrings(std::string& s, std::vector<std::string>& v)
{
	std::string().swap(s);
	std::vector<std::string>().swap(v);
}

#elif defined(TOY_SECOND)

static bool BeforeAdd(CivHookCall&, const FakeUnit*, int&, int&, int&)
{
	++s_beforeCalls;
	s_host->Log(s_host->pluginIndex, "before add");
	return false;
}

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result *= 2;
}

static int ReplaceSubtract(int (*original)(const FakeUnit*, int, int), const FakeUnit* self, int a, int b)
{
	return original(self, a, b) * 10;
}

static int ReplaceGrow(int (*original)(const FakeUnit*, int), const FakeUnit* self, int x)
{
	return original(self, x) + 100;
}

TOY_DESCRIPTION("Toy Second");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterBefore<CivHooks::FakeUnit_add>(s_host, &BeforeAdd);
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	CivRegisterReplace<CivHooks::FakeUnit_Subtract>(s_host, &ReplaceSubtract);
	CivRegisterReplace<CivHooks::FakeUnit_Grow>(s_host, &ReplaceGrow);
	return true;
}

#elif defined(TOY_CHANGE)

static bool BeforeAdd(CivHookCall& call, const FakeUnit*, int& a, int& b, int&)
{
	call.note = NoteOf(7);
	if (a == 12)
		a = 13;
	else
		b = 10;
	return false;
}

static void AfterAdd(const CivHookCall& call, const FakeUnit*, int a, int b, int&)
{
	char line[64];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "after add sees a %d b %d note %d", a, b, NoteValue(call));
	s_host->Log(s_host->pluginIndex, line);
}

static bool BeforeSubtract(CivHookCall&, const FakeUnit*, int& a, int&, int&)
{
	a = 9;
	return false;
}

static bool BeforeHalf(CivHookCall&, const FakeUnit*, int& v, int&)
{
	v = 40;
	return false;
}

static bool BeforeGreet(CivHookCall&, const FakeUnit*, std::string& who, std::string&)
{
	who = "changed";
	return false;
}

TOY_DESCRIPTION("Toy Change");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterBefore<CivHooks::FakeUnit_add>(s_host, &BeforeAdd);
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	CivRegisterBefore<CivHooks::FakeUnit_Subtract>(s_host, &BeforeSubtract);
	CivRegisterBefore<CivHooks::FakeUnit_Half>(s_host, &BeforeHalf);
	CivRegisterBefore<CivHooks::FakeUnit_Greet>(s_host, &BeforeGreet);
	return true;
}

#elif defined(TOY_RECORD)

static void LogRecord(const char* format, int first, int second = 0)
{
	char line[64];
	_snprintf_s(line, sizeof(line), _TRUNCATE, format, first, second);
	s_host->Log(s_host->pluginIndex, line);
}

static bool BeforeAdd(CivHookCall& call, const FakeUnit*, int& a, int&, int&)
{
	call.note = NoteOf(a + 1000);
	return a == 99;
}

static void AfterAdd(const CivHookCall& call, const FakeUnit*, int, int, int&)
{
	LogRecord("add note %d vetoed %d", NoteValue(call), call.vetoed ? 1 : 0);
}

static bool BeforeSubtractFirst(CivHookCall& call, const FakeUnit*, int&, int&, int&)
{
	call.note = NoteOf(NoteValue(call) + 1);
	return false;
}

static bool BeforeSubtractSecond(CivHookCall& call, const FakeUnit*, int&, int&, int&)
{
	call.note = NoteOf(NoteValue(call) + 2);
	return false;
}

static void AfterSubtract(const CivHookCall& call, const FakeUnit*, int, int, int&)
{
	LogRecord("subtract note %d", NoteValue(call));
}

static bool BeforeCountdown(CivHookCall& call, const FakeUnit*, int& n, int&)
{
	call.note = NoteOf(n + 1);
	return false;
}

static void AfterCountdown(const CivHookCall& call, const FakeUnit*, int n, int&)
{
	LogRecord("countdown %d note %d", n, NoteValue(call));
}

static void AfterHalf(const CivHookCall& call, const FakeUnit*, int, int&)
{
	LogRecord("half note %d vetoed %d", NoteValue(call), call.vetoed ? 1 : 0);
}

static bool BeforeName(CivHookCall& call, const FakeUnit*, const std::string*&)
{
	call.note = NoteOf(5);
	return false;
}

static const std::string& ReplaceName(CivHooks::FakeUnit_name::Original original, const FakeUnit* self)
{
	s_host->Log(s_host->pluginIndex, "replacement of name runs");
	return original(self);
}

static void AfterName(const CivHookCall& call, const FakeUnit*, const std::string*&)
{
	LogRecord("name note %d vetoed %d", NoteValue(call), call.vetoed ? 1 : 0);
}

TOY_DESCRIPTION("Toy Record");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterBefore<CivHooks::FakeUnit_add>(s_host, &BeforeAdd);
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	CivRegisterBefore<CivHooks::FakeUnit_Subtract>(s_host, &BeforeSubtractFirst);
	CivRegisterBefore<CivHooks::FakeUnit_Subtract>(s_host, &BeforeSubtractSecond);
	CivRegisterAfter<CivHooks::FakeUnit_Subtract>(s_host, &AfterSubtract);
	// After-hook first, so the before-hook's record is found through the after-hooks.
	CivRegisterAfter<CivHooks::FakeUnit_Countdown>(s_host, &AfterCountdown);
	CivRegisterBefore<CivHooks::FakeUnit_Countdown>(s_host, &BeforeCountdown);
	CivRegisterBefore<CivHooks::FakeUnit_name>(s_host, &BeforeName);
	CivRegisterReplace<CivHooks::FakeUnit_name>(s_host, &ReplaceName);
	CivRegisterAfter<CivHooks::FakeUnit_Half>(s_host, &AfterHalf);
	CivRegisterAfter<CivHooks::FakeUnit_name>(s_host, &AfterName);
	return true;
}

#elif defined(TOY_SHAPES)

static void AfterTwice(const CivHookCall&, int, int& result)
{
	result += 1000;
}

static void AfterScale(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 1000;
}

static void AfterLevel(const CivHookCall&, const FakeUnit*, int& result)
{
	result += 1000;
}

static void AfterGreet(const CivHookCall&, const FakeUnit*, std::string, std::string& result)
{
	result += "!";
}

static void AfterEquals(const CivHookCall&, const FakeUnit*, const FakeUnit&, bool& result)
{
	result = !result;
}

static void AfterHeal(const CivHookCall&, const FakeUnit*, int, int& result)
{
	result += 1000;
}

static void AfterRange(const CivHookCall&, const FakeUnit*, int& result)
{
	result += 1000;
}

static bool BeforeIgnore(CivHookCall&, FakeUnit*, int&)
{
	++s_beforeCalls;
	return false;
}

static void AfterPlusThousand(const CivHookCall&, int, int& result)
{
	result += 1000;
}

static void AfterUnannounced(const CivHookCall&, int, int, int& result)
{
	result += 1000;
}

TOY_DESCRIPTION("Toy Shapes");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_Twice>(s_host, &AfterTwice);
	CivRegisterAfter<CivHooks::FakeUnit_Scale>(s_host, &AfterScale);
	CivRegisterAfter<CivHooks::FakeUnit_Level>(s_host, &AfterLevel);
	CivRegisterAfter<CivHooks::FakeUnit_Greet>(s_host, &AfterGreet);
	CivRegisterAfter<CivHooks::FakeUnit_op_eq>(s_host, &AfterEquals);
	CivRegisterBefore<CivHooks::FakeUnit_Ignore>(s_host, &BeforeIgnore);
	CivRegisterAfter<CivHooks::FakeUnit_Heal>(s_host, &AfterHeal);
	CivRegisterAfter<CivHooks::FakeUnit_Range>(s_host, &AfterRange);
	CivRegisterAfter<CivHooks::FakeRules_Bonus>(s_host, &AfterPlusThousand);
	CivRegisterAfter<CivHooks::FakeRules_Penalty>(s_host, &AfterPlusThousand);
	CivRegisterAfter<CivHooks::fake_engine_cpp_Helper>(s_host, &AfterPlusThousand);
	CivRegisterAfter<CivHooks::Unannounced>(s_host, &AfterUnannounced);
	return true;
}

#elif defined(TOY_CONFLICT)

static void ReplaceNotify(NotifyFn, FakeUnit* self, int amount)
{
	self->m_notified -= amount;
}

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 1000000;
}

static int ReplaceGrow(int (*)(const FakeUnit*, int), const FakeUnit*, int)
{
	return -1;
}

TOY_DESCRIPTION("Toy Conflict");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	CivRegisterReplace<CivHooks::FakeUnit_Grow>(s_host, &ReplaceGrow);
	LogResult("replace result", CivRegisterReplace<CivHooks::FakeUnit_notify>(s_host, &ReplaceNotify));
	return true;
}

#elif defined(TOY_NEWER) || defined(TOY_MAJOR) || defined(TOY_NO_VERSION) || defined(TOY_OLDER) || defined(TOY_LATER_RELEASE)

// Bazaar must refuse these toys before running them; the log line and hooks show it if it does not.
static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result = 999999;
}

#if defined(TOY_NEWER)
TOY_DESCRIPTION("Toy Newer");
#elif defined(TOY_MAJOR)
TOY_DESCRIPTION("Toy Major");
#elif defined(TOY_OLDER)
TOY_DESCRIPTION("Toy Older");
#elif defined(TOY_LATER_RELEASE)
TOY_DESCRIPTION("Toy Later Release");
#else
TOY_DESCRIPTION("Toy No Version");
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	host->Log(host->pluginIndex, "starting");
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&SayYes);
	return true;
}

#elif defined(TOY_FAULT)

static int s_explodeLine = 0;

static __declspec(noinline) int Explode()
{
	int* volatile nowhere = 0;
	return *nowhere;
}

TOY_EXPORT int ToyExplodeLine()
{
	return s_explodeLine;
}

// The statement after the call starts a new line, so the return address names that line rather than the call's.
static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	s_explodeLine = __LINE__ + 1;
	Explode();
	result = 7;
}

TOY_DESCRIPTION("Toy Fault");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	return true;
}

#elif defined(TOY_FAULT_REPLACE)

static const int ReplaceLevel(const int (*)(const FakeUnit*), const FakeUnit*)
{
	int (*volatile nothing)() = 0;
	return nothing() + 1;
}

TOY_DESCRIPTION("Toy Fault Replace");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_Level>(s_host, &ReplaceLevel);
	return true;
}

#elif defined(TOY_FAULT_BEFORE) || defined(TOY_FAULT_KEPT)

static bool BeforeAdd(CivHookCall&, const FakeUnit*, int&, int&, int&)
{
	int* volatile nowhere = 0;
	return *nowhere == 1;
}

#if defined(TOY_FAULT_BEFORE)
TOY_DESCRIPTION("Toy Fault Before");
#else
TOY_DESCRIPTION("Toy Fault Kept");
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterBefore<CivHooks::FakeUnit_add>(s_host, &BeforeAdd);
	return true;
}

#elif defined(TOY_KEPT)

TOY_DESCRIPTION("Toy Kept");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_notify>(s_host, &ReplaceNothing);
	return true;
}

#elif defined(TOY_ENTRY_FAULT)

TOY_DESCRIPTION("Toy Entry Fault");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	volatile int zero = 0;
	return 10 / zero == 1;
}

#elif defined(TOY_ENTRY_BREAK)

TOY_DESCRIPTION("Toy Entry Break");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	__debugbreak();
	return true;
}

#elif defined(TOY_BENCH)

static void AfterSquare(const CivHookCall&, int, int&)
{
}

TOY_DESCRIPTION("Toy Bench");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::Square>(s_host, &AfterSquare);
	return true;
}

#elif defined(TOY_REENTRANT)

static ToyHostCallFn* s_hostCall = 0;
static int s_hostCallResult = -1;
static bool s_breakNextCall = false;

static void AfterTwice(const CivHookCall&, int, int&)
{
	if (s_breakNextCall)
	{
		s_breakNextCall = false;
		__debugbreak();
	}
	if (s_hostCall)
		s_hostCallResult = s_hostCall() ? 1 : 0;
}

TOY_EXPORT void ToySetHostCall(ToyHostCallFn* call)
{
	s_hostCall = call;
}

TOY_EXPORT int ToyHostCallResult()
{
	return s_hostCallResult;
}

TOY_EXPORT void ToyBreakOnNextCall()
{
	s_breakNextCall = true;
}

TOY_DESCRIPTION("Toy Reentrant");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_Twice>(s_host, &AfterTwice);
	return true;
}

#elif defined(TOY_THREADS)

// Without this, windows.h brings in winsock.h, whose s_host macro would rename the toys' s_host.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>

static volatile LONG s_stop = 0;
static HANDLE s_thread = 0;
static bool s_leaveRunning = false;

static DWORD WINAPI WindowsLoop(void*)
{
	while (!s_stop)
		Sleep(5);
	return 0;
}

static unsigned __stdcall RuntimeLoop(void*)
{
	while (!s_stop)
		Sleep(5);
	return 0;
}

static void StopThread()
{
	if (!s_thread || s_leaveRunning)
		return;
	InterlockedExchange(&s_stop, 1);
	WaitForSingleObject(s_thread, INFINITE);
	CloseHandle(s_thread);
	s_thread = 0;
}

TOY_EXPORT void ToyStartThread(int throughRuntime)
{
	s_stop = 0;
	s_thread = throughRuntime ? (HANDLE)_beginthreadex(0, 0, &RuntimeLoop, 0, 0, 0) : CreateThread(0, 0, &WindowsLoop, 0, 0, 0);
}

TOY_EXPORT void ToyLeaveThreadRunning()
{
	s_leaveRunning = true;
}

TOY_DESCRIPTION("Toy Threads");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_ownShutdown = &StopThread;
	return true;
}

#elif defined(TOY_OVERLAP)

static ToyWaitFn* s_wait = 0;

static int ReplaceAdd(int (*original)(const FakeUnit*, int, int), const FakeUnit* self, int caller, int b)
{
	if (s_wait)
		s_wait(caller);
	return original(self, caller, b);
}

TOY_EXPORT void ToySetWait(ToyWaitFn* wait)
{
	s_wait = wait;
}

TOY_DESCRIPTION("Toy Overlap");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_add>(s_host, &ReplaceAdd);
	return true;
}

#elif defined(TOY_DECLINE) || defined(TOY_LATE_FAULT) || defined(TOY_DECLINE_ALL_LOADED) || defined(TOY_FAULT_ALL_LOADED)

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 500000;
}

#if !defined(TOY_LATE_FAULT)
static int TimesFive(int n)
{
	return n * 5;
}

static void SaveNothing(void*)
{
}

static void LoadNothing(const void*, int)
{
}
#endif

#if defined(TOY_DECLINE)
TOY_DESCRIPTION("Toy Decline");
#elif defined(TOY_DECLINE_ALL_LOADED)
TOY_DESCRIPTION("Toy Decline All Loaded");
#elif defined(TOY_FAULT_ALL_LOADED)
TOY_DESCRIPTION("Toy Fault All Loaded");
#else
TOY_DESCRIPTION("Toy Late Fault");
#endif

#if defined(TOY_DECLINE_ALL_LOADED)
TOY_EXPORT bool CivPluginAllLoaded(const CivHostInfo*)
{
	return false;
}
#elif defined(TOY_FAULT_ALL_LOADED)
TOY_EXPORT bool CivPluginAllLoaded(const CivHostInfo*)
{
	volatile int zero = 0;
	return 10 / zero == 1;
}
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
#if !defined(TOY_LATE_FAULT)
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&SayYes);
	host->DeclareValue(host->pluginIndex, CIV_ON_UNIT, CIV_VALUE_INT, "Kills", CIV_VALUE_PUBLISHED, 0);
	CivPublishFunction(host, "Doubled", &TimesFive);
	host->RegisterSaveData(host->pluginIndex, &SaveNothing, &LoadNothing);
#if defined(TOY_DECLINE_ALL_LOADED)
	LogResult("replace result", CivRegisterReplace<CivHooks::FakeUnit_notify>(s_host, &ReplaceNothing));
#endif
#if defined(TOY_DECLINE)
	return false;
#else
	return true;
#endif
#else
	CivRegisterAfter<CivHooks::FakeUnit_add>(s_host, &AfterAdd);
	RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&SayYes);
	volatile int zero = 0;
	return 10 / zero == 1;
#endif
}

#elif defined(TOY_DECLINE_TWIN)

TOY_DESCRIPTION_ID("Toy Decline", "Toy Decline Twin");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	return true;
}

#elif defined(TOY_BAD_HOOKS)

#include "ToyGoneHook.h"

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 700000;
}

static int ReplaceRangeFirst(int (*)(const FakeUnit*), const FakeUnit*)
{
	return 500;
}

static int ReplaceRangeSecond(int (*)(const FakeUnit*), const FakeUnit*)
{
	return 600;
}

TOY_DESCRIPTION("Toy Bad Hooks");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	LogResult("unknown id", Register(1000000, CIV_HOOK_AFTER, (void*)&AfterAdd));
	LogResult("negative id", Register(-1, CIV_HOOK_AFTER, (void*)&AfterAdd));
	LogResult("kind past the last", Register(CivHooks::FakeUnit_add::ID, CIV_HOOK_REPLACE + 1, (void*)&AfterAdd));
	LogResult("negative kind", Register(CivHooks::FakeUnit_add::ID, -1, (void*)&AfterAdd));
	LogResult("no function", Register(CivHooks::FakeUnit_add::ID, CIV_HOOK_AFTER, 0));
	LogResult("hook point that is gone", Register(TOY_GONE_HOOK_ID, CIV_HOOK_AFTER, (void*)&AfterAdd));
	LogResult("an index not its own",
		host->RegisterHook(host->pluginIndex + 1, CivHooks::FakeUnit_add::ID, CIV_HOOK_AFTER, (void*)&AfterAdd, 0));
	LogResult("hand-placed hook for an index not its own",
		host->RegisterHandHook(host->pluginIndex + 1, CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&SayYes, 0));
	CivRegisterReplace<CivHooks::FakeUnit_Range>(s_host, &ReplaceRangeFirst);
	LogResult("second replace", CivRegisterReplace<CivHooks::FakeUnit_Range>(s_host, &ReplaceRangeSecond));
	LogResult("hand-placed hook past the last", RegisterHand(CIV_HAND_HOOK_COUNT, (void*)&SayYes));
	LogResult("negative hand-placed hook", RegisterHand(-1, (void*)&SayYes));
	LogResult("hand-placed hook with no function", RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, 0));
	return true;
}

#elif defined(TOY_OVERFLOW)

static int Deeper(int depth)
{
	volatile char room[512];
	room[depth % 512] = 1;
	return depth < 0 ? 0 : Deeper(depth + 1) + room[0];
}

static void AfterRange(const CivHookCall&, const FakeUnit*, int& result)
{
	result += Deeper(0);
}

TOY_DESCRIPTION("Toy Overflow");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_Range>(s_host, &AfterRange);
	return true;
}

#elif defined(TOY_THROW)

static void AfterRange(const CivHookCall&, const FakeUnit*, int&)
{
	throw std::runtime_error("thrown from a plugin hook");
}

TOY_DESCRIPTION("Toy Throw");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_Range>(s_host, &AfterRange);
	return true;
}

#elif defined(TOY_VETO)

static bool BeforeSubtract(CivHookCall&, const FakeUnit*, int& a, int&, int& result)
{
	if (a != 99)
		return false;
	result = 77;
	return true;
}

static bool BeforeScale(CivHookCall&, const FakeUnit*, int& v, int&, int&)
{
	return v == 99;
}

static bool s_nameWithResult = false;

static bool BeforeName(CivHookCall&, const FakeUnit*, const std::string*& result)
{
	static const std::string vetoed("Vetoed Warrior");
	if (s_nameWithResult)
		result = &vetoed;
	return true;
}

TOY_EXPORT void ToyVetoNameWithResult()
{
	s_nameWithResult = true;
}

static bool BeforeGreet(CivHookCall&, const FakeUnit*, std::string& who, std::string& result)
{
	if (who == "veto")
		result = "Vetoed";
	return who == "veto" || who == "quiet";
}

TOY_DESCRIPTION("Toy Veto");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterBefore<CivHooks::FakeUnit_Subtract>(s_host, &BeforeSubtract);
	CivRegisterBefore<CivHooks::FakeUnit_Scale>(s_host, &BeforeScale);
	CivRegisterBefore<CivHooks::FakeUnit_name>(s_host, &BeforeName);
	CivRegisterBefore<CivHooks::FakeUnit_Greet>(s_host, &BeforeGreet);
	return true;
}

#elif defined(TOY_NO_SHUTDOWN)

TOY_DESCRIPTION("Toy No Shutdown");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	return true;
}

#elif defined(TOY_HAND) || defined(TOY_HAND_SECOND)

#if defined(TOY_HAND)
static const int kPlayedPlayer = 3;
#else
static const int kPlayedPlayer = 5;
#endif

static bool PlaysPlayer(int player)
{
	LogResult("asked about player", player);
	return player == kPlayedPlayer;
}

#if defined(TOY_HAND)
static void HeardNotification(int player, int notificationType, const char* message, const char* summary, int x, int y, int data1, int data2,
	int lookupIndex)
{
	char line[256];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "notification %d %d [%s] [%s] %d %d %d %d %d", player, notificationType, message, summary, x, y,
		data1, data2, lookupIndex);
	s_host->Log(s_host->pluginIndex, line);
}
#else
// Written as a plugin built before the lookup index was added.
static void HeardNotification(int player, int notificationType, const char* message, const char* summary, int x, int y, int data1, int data2)
{
	char line[256];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "notification %d %d [%s] [%s] %d %d %d %d", player, notificationType, message, summary, x, y, data1, data2);
	s_host->Log(s_host->pluginIndex, line);
}
#endif

#if defined(TOY_HAND)
static bool KeepsSlot(int player)
{
	return player == 4;
}

static void HeardPopup(int player, int popupType, int data1, int data2, int data3, bool option1, bool option2, const char* text)
{
	char line[256];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "popup %d %d %d %d %d %d %d [%s]", player, popupType, data1, data2, data3, option1, option2, text);
	s_host->Log(s_host->pluginIndex, line);
}

static void HeardDeal(int fromPlayer, int toPlayer, int actingPlayer, bool accepted, bool finalized)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "deal %d %d %d %d %d", fromPlayer, toPlayer, actingPlayer, accepted, finalized);
	s_host->Log(s_host->pluginIndex, line);
}

// The fake engine hands its own unit through the hook's CvUnit pointer.
static void HeardOrdersCancelled(CvUnit* unit, int reason)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "orders cancelled %s %d", reinterpret_cast<FakeUnit*>(unit)->m_name.c_str(), reason);
	s_host->Log(s_host->pluginIndex, line);
}

static void HeardUnitReplaced(int oldOwner, int oldUnit, CvUnit* newUnit)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "unit replaced %d %d %s", oldOwner, oldUnit, reinterpret_cast<FakeUnit*>(newUnit)->m_name.c_str());
	s_host->Log(s_host->pluginIndex, line);
}

static void HeardCityReplaced(int oldOwner, int oldCity, CvCity* newCity)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "city replaced %d %d %s", oldOwner, oldCity, newCity ? "by a new city" : "by nothing");
	s_host->Log(s_host->pluginIndex, line);
}
#endif

#if defined(TOY_HAND)
TOY_DESCRIPTION("Toy Hand");
#else
TOY_DESCRIPTION("Toy Hand Second");
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
#if defined(TOY_HAND)
	RegisterHand(CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&KeepsSlot);
	RegisterHand(CIV_HAND_POPUP_RAISED, (void*)&HeardPopup);
	RegisterHand(CIV_HAND_DEAL_RESOLVED, (void*)&HeardDeal);
	RegisterHand(CIV_HAND_UNIT_ORDERS_CANCELLED, (void*)&HeardOrdersCancelled);
	RegisterHand(CIV_HAND_UNIT_REPLACED, (void*)&HeardUnitReplaced);
	RegisterHand(CIV_HAND_CITY_REPLACED, (void*)&HeardCityReplaced);
#else
#endif
	RegisterHand(CIV_HAND_IS_PLUGIN_CONTROLLED_PLAYER, (void*)&PlaysPlayer);
	RegisterHand(CIV_HAND_NOTIFICATION_ADDED, (void*)&HeardNotification);
	return true;
}

#elif defined(TOY_HAND_FAULT)

static bool FaultWhenAsked(int)
{
	int* volatile nowhere = 0;
	*nowhere = 1;
	return true;
}

TOY_DESCRIPTION("Toy Hand Fault");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	RegisterHand(CIV_HAND_IS_PLUGIN_CONTROLLED_PLAYER, (void*)&FaultWhenAsked);
	return true;
}

#elif defined(TOY_HAND_REPLACE)

static void ReplaceCancelOrders(void (*)(FakeUnit*, int), FakeUnit* self, int)
{
	self->m_notified = -1;
}

static int ReplaceRange(int (*original)(const FakeUnit*), const FakeUnit* self)
{
	return original(self) + 100;
}

static int ReplaceReach(int (*)(const FakeUnit*), const FakeUnit*)
{
	return 30;
}

static void HeardOrdersCancelled(CvUnit*, int reason)
{
	LogResult("heard its own cancelled orders", reason);
}

// A second function running a hand-placed hook Toy Hand uses, so the two plugins conflict at two places.
static bool ReplacePlayedByPlugin(bool (*original)(const FakeUnit*, int), const FakeUnit* self, int player)
{
	return original(self, player);
}

TOY_DESCRIPTION("Toy Hand Replace");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_CancelOrders>(s_host, &ReplaceCancelOrders);
	CivRegisterReplace<CivHooks::FakeUnit_PlayedByPlugin>(s_host, &ReplacePlayedByPlugin);
	CivRegisterReplace<CivHooks::FakeUnit_Range>(s_host, &ReplaceRange);
	CivRegisterReplace<CivHooks::FakeUnit_Reach>(s_host, &ReplaceReach);
	RegisterHand(CIV_HAND_UNIT_ORDERS_CANCELLED, (void*)&HeardOrdersCancelled);
	return true;
}

#elif defined(TOY_TAKE_REPLACE)

static void ReplaceTake(void (*)(FakeUnit*, int, int), FakeUnit*, int, int)
{
}

TOY_DESCRIPTION("Toy Take Replace");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_TakeCity>(s_host, &ReplaceTake);
	CivRegisterReplace<CivHooks::FakeUnit_TakeUnit>(s_host, &ReplaceTake);
	return true;
}

#elif defined(TOY_SETTINGS)

static void AfterAddBig(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 1000;
}

static void AfterAddSmall(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 10000;
}

static void ReplaceTakeCity(void (*)(FakeUnit*, int, int), FakeUnit*, int, int)
{
}

static int ReplaceRangeA(int (*)(const FakeUnit*), const FakeUnit*)
{
	return 71;
}

static int ReplaceRangeB(int (*)(const FakeUnit*), const FakeUnit*)
{
	return 72;
}

static bool KeepSlotOpen(int)
{
	return true;
}

TOY_DESCRIPTION("Toy Settings")
	CIV_SETTING_ON_OFF("BIG", "Big", true, "Adds 1000 to every sum.")
	CIV_SETTING_ON_OFF("SMALL", "Small", false, "Adds 10000 to every sum.")
	CIV_SETTING_NUMBER("STRENGTH", "Strength", 3, -2, 10, "How strong it is.")
	CIV_CHOICE("PACE", "SLOW", "Slow")
	CIV_SETTING_CHOICE("PACE", "Pace", "NORMAL", "How fast it goes.")
	CIV_CHOICE("PACE", "NORMAL", "Normal")
	CIV_CHOICE("PACE", "FAST", "Fast")
	CIV_SETTING_ON_OFF("TAKER", "Taker", true, "Replaces TakeCity.")
	CIV_SETTING_ON_OFF("TWIN_A", "Twin A", false, "Replaces Range.")
	CIV_SETTING_ON_OFF("TWIN_B", "Twin B", false, "Replaces Range too.");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	char line[256];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "entry: BIG=%d SMALL=%d STRENGTH=%d PACE=%d TAKER=%d TWIN_A=%d TWIN_B=%d", CivGetSetting(host, "BIG"),
		CivGetSetting(host, "SMALL"), CivGetSetting(host, "STRENGTH"), CivGetSetting(host, "PACE"), CivGetSetting(host, "TAKER"),
		CivGetSetting(host, "TWIN_A"), CivGetSetting(host, "TWIN_B"));
	host->Log(host->pluginIndex, line);
	const int big = CivRegisterAfter<CivHooks::FakeUnit_add>(host, &AfterAddBig, "BIG");
	const int small = CivRegisterAfter<CivHooks::FakeUnit_add>(host, &AfterAddSmall, "SMALL");
	const int taker = CivRegisterReplace<CivHooks::FakeUnit_TakeCity>(host, &ReplaceTakeCity, "TAKER");
	const int twinA = CivRegisterReplace<CivHooks::FakeUnit_Range>(host, &ReplaceRangeA, "TWIN_A");
	const int twinB = CivRegisterReplace<CivHooks::FakeUnit_Range>(host, &ReplaceRangeB, "TWIN_B");
	const int number = CivRegisterAfter<CivHooks::FakeUnit_add>(host, &AfterAddBig, "STRENGTH");
	const int unknown = CivRegisterAfter<CivHooks::FakeUnit_add>(host, &AfterAddBig, "NOPE");
	const int handSmall = host->RegisterHandHook(host->pluginIndex, CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&KeepSlotOpen, "SMALL");
	const int handUnknown = host->RegisterHandHook(host->pluginIndex, CIV_HAND_KEEP_DEAD_SLOT_OPEN, (void*)&KeepSlotOpen, "NOPE");
	_snprintf_s(line, sizeof(line), _TRUNCATE, "registered: big=%d small=%d taker=%d twinA=%d twinB=%d number=%d unknown=%d handSmall=%d handUnknown=%d",
		big, small, taker, twinA, twinB, number, unknown, handSmall, handUnknown);
	host->Log(host->pluginIndex, line);
	int unread = -7;
	_snprintf_s(line, sizeof(line), _TRUNCATE, "unknown setting read: %s, value %d", host->GetSetting(host->pluginIndex, "NOPE", &unread) ? "true" : "false",
		unread);
	host->Log(host->pluginIndex, line);
	host->Log(host->pluginIndex, host->IsRunning(host->pluginIndex, "", "Toy Second") ? "Toy Second running: yes" : "Toy Second running: no");
	return true;
}

#elif defined(TOY_SETTINGS_TAKEN)

static void ReplaceTake(void (*)(FakeUnit*, int, int), FakeUnit*, int, int)
{
}

TOY_DESCRIPTION("Toy Settings Taken") CIV_SETTING_ON_OFF("CITY", "City", true, "Replaces TakeCity.");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_TakeUnit>(host, &ReplaceTake);
	return CivRegisterReplace<CivHooks::FakeUnit_TakeCity>(host, &ReplaceTake, "CITY") == CIV_HOOK_OK;
}

#elif defined(TOY_SETTINGS_KEPT)

static void ReplaceTake(void (*)(FakeUnit*, int, int), FakeUnit*, int, int)
{
}

TOY_DESCRIPTION("Toy Settings Kept") CIV_SETTING_ON_OFF("CITY", "City", true, "Replaces TakeCity.");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_faultOnShutdown = CivRegisterReplace<CivHooks::FakeUnit_TakeCity>(host, &ReplaceTake, "CITY") == CIV_HOOK_REPLACE_TAKEN;
	return true;
}

#elif defined(TOY_SETTINGS_OWN)

static int ReplaceSubtractBySetting(int (*)(const FakeUnit*, int, int), const FakeUnit*, int, int)
{
	return 1;
}

static int ReplaceSubtractAlways(int (*)(const FakeUnit*, int, int), const FakeUnit*, int, int)
{
	return 2;
}

static int ReplaceCountdownAlways(int (*)(const FakeUnit*, int), const FakeUnit*, int)
{
	return 3;
}

static int ReplaceCountdownBySetting(int (*)(const FakeUnit*, int), const FakeUnit*, int)
{
	return 4;
}

static int ReplaceScaleBySetting(int (*)(const FakeUnit*, int, int), const FakeUnit*, int, int)
{
	return 5;
}

static int ReplaceScaleAlways(int (*)(const FakeUnit*, int, int), const FakeUnit*, int, int)
{
	return 6;
}

static int ReplaceHalfFirst(int (*)(const FakeUnit*, int), const FakeUnit*, int)
{
	return 7;
}

static int ReplaceHalfSecond(int (*)(const FakeUnit*, int), const FakeUnit*, int)
{
	return 8;
}

TOY_DESCRIPTION("Toy Settings Own")
	CIV_SETTING_ON_OFF("SUBTRACT", "Subtract", true, "Replaces Subtract.")
	CIV_SETTING_ON_OFF("COUNTDOWN", "Countdown", true, "Replaces Countdown.")
	CIV_SETTING_ON_OFF("SCALE_A", "Scale A", true, "Replaces Scale.")
	CIV_SETTING_ON_OFF("SCALE_B", "Scale B", true, "Replaces Scale too.")
	CIV_SETTING_ON_OFF("HALF", "Half", true, "Replaces Half twice.");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterReplace<CivHooks::FakeUnit_Subtract>(host, &ReplaceSubtractBySetting, "SUBTRACT");
	CivRegisterReplace<CivHooks::FakeUnit_Subtract>(host, &ReplaceSubtractAlways);
	CivRegisterReplace<CivHooks::FakeUnit_Countdown>(host, &ReplaceCountdownAlways);
	CivRegisterReplace<CivHooks::FakeUnit_Countdown>(host, &ReplaceCountdownBySetting, "COUNTDOWN");
	CivRegisterReplace<CivHooks::FakeUnit_Scale>(host, &ReplaceScaleBySetting, "SCALE_A");
	CivRegisterReplace<CivHooks::FakeUnit_Scale>(host, &ReplaceScaleBySetting, "SCALE_B");
	CivRegisterReplace<CivHooks::FakeUnit_Scale>(host, &ReplaceScaleAlways);
	CivRegisterReplace<CivHooks::FakeUnit_Half>(host, &ReplaceHalfFirst, "HALF");
	CivRegisterReplace<CivHooks::FakeUnit_Half>(host, &ReplaceHalfSecond, "HALF");
	return true;
}

#elif defined(TOY_SETTINGS_CONFLICT)

static void AfterAdd(const CivHookCall&, const FakeUnit*, int, int, int& result)
{
	result += 5;
}

TOY_DESCRIPTION("Toy Settings Conflict")
	CIV_SETTING_ON_OFF("WITH_SECOND", "With Second", true, "Clashes with Toy Second.")
	CIV_CONFLICTS_WITH_SETTING("", "Toy Second", "WITH_SECOND");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivRegisterAfter<CivHooks::FakeUnit_add>(host, &AfterAdd, "WITH_SECOND");
	return true;
}

#elif defined(TOY_ORDINALS)

TOY_DESCRIPTION("Toy Ordinals");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	return true;
}

#elif defined(TOY_NEWER_IMPORTS) || defined(TOY_LOAD_FAILS)

// Provided by no DLL, as a function an older Bazaar lacks would be: Windows cannot load this toy at all.
extern "C" __declspec(dllimport) int ToyAbsentFunction();

#if defined(TOY_NEWER_IMPORTS)
TOY_DESCRIPTION("Toy Newer Imports");
#else
TOY_DESCRIPTION("Toy Load Fails");
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	return ToyAbsentFunction() == 0;
}

#elif defined(TOY_BAD_DESCRIPTION)

TOY_EXPORT const char CivPluginDescription[] = CIV_PLUGIN_DESCRIPTION_TEXT("Toy Bad Description", "", "1.0");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	host->Log(host->pluginIndex, "a refused description ran");
	return true;
}

#elif defined(TOY_LONG_DESCRIPTION)

#define TOY_X4(x) x, x, x, x
#define TOY_X65536(x) TOY_X4(TOY_X4(TOY_X4(TOY_X4(TOY_X4(TOY_X4(TOY_X4(TOY_X4(x))))))))
TOY_EXPORT const char CivPluginDescription[] = {TOY_X65536('x'), 0};

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	host->Log(host->pluginIndex, "a refused description ran");
	return true;
}

#elif defined(TOY_NO_DESCRIPTION)

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	host->Log(host->pluginIndex, "a refused description ran");
	return true;
}

#elif defined(TOY_LUA)

#include <setjmp.h>

static int LuaTwo(lua_State*)
{
	return 2;
}

static int LuaMinusOne(lua_State*)
{
	return -1;
}

static int LuaCrash(lua_State*)
{
	int* volatile nowhere = 0;
	return *nowhere;
}

// The tests pass a jmp_buf as the lua_State, so this leaves as a Lua error does: by longjmp, past the crash guard.
static int LuaError(lua_State* L)
{
	longjmp(*reinterpret_cast<jmp_buf*>(L), 1);
	return 0;
}

TOY_DESCRIPTION("Toy Lua");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	// In the order test_lua.cpp names them.
	host->PushLuaFunction(host->pluginIndex, 0, &LuaTwo);
	host->PushLuaFunction(host->pluginIndex, 0, &LuaMinusOne);
	host->PushLuaFunction(host->pluginIndex, 0, &LuaCrash);
	host->PushLuaFunction(host->pluginIndex, 0, &LuaError);
	host->PushLuaFunction(host->pluginIndex + 100, 0, &LuaTwo);
	host->PushLuaFunction(-1, 0, &LuaTwo);
	host->PushLuaFunction(host->pluginIndex - 1, 0, &LuaTwo);
	return true;
}

#elif defined(TOY_SAVE) || defined(TOY_SAVE_SECOND) || defined(TOY_SAVE_TWIN)

static int s_saveValue = 0;
static int s_loads = 0;
static bool s_hadData = false;
static int s_crashNext = 0;
static int s_registered[4] = {-1, -1, -1, -1};
static void* s_keptSaving = 0;
static bool s_writeKept = false;

static void SaveData(void* saving)
{
	if (s_writeKept && s_keptSaving)
		s_host->WriteSaveData(s_keptSaving, "z", 1);
	s_writeKept = false;
	s_keptSaving = saving;
	CivSaveWriter out(s_host, saving);
	if (s_crashNext == 1)
	{
		s_crashNext = 0;
		out.WriteInt(12345);
		int* volatile nowhere = 0;
		*nowhere = 1;
	}
	out.WriteInt(s_saveValue);
	out.WriteText("toy");
}

static void LoadData(const void* data, int size)
{
	++s_loads;
	if (s_crashNext == 2)
	{
		s_crashNext = 0;
		int* volatile nowhere = 0;
		*nowhere = 1;
	}
	CivSaveReader in(data, size);
	s_hadData = data != 0;
	s_saveValue = in.ReadInt(0);
	if (data && (in.ReadText("") != "toy" || in.ReadInt(77) != 77))
		s_saveValue = -1;
}

TOY_EXPORT void ToySaveSet(int value)
{
	s_saveValue = value;
}

TOY_EXPORT int ToySaveValue()
{
	return s_saveValue;
}

TOY_EXPORT int ToySaveLoads()
{
	return s_loads;
}

TOY_EXPORT bool ToySaveHadData()
{
	return s_hadData;
}

TOY_EXPORT void ToySaveCrashNext(int where)
{
	s_crashNext = where;
}

TOY_EXPORT int ToySaveRegistered(int attempt)
{
	if (attempt < 4)
		return s_registered[attempt];
	return s_host->RegisterSaveData(s_host->pluginIndex, &SaveData, &LoadData);
}

TOY_EXPORT void ToySaveWriteKept()
{
	s_writeKept = true;
}

#if defined(TOY_SAVE)
TOY_DESCRIPTION_ID("save", "Toy Save");
#elif defined(TOY_SAVE_SECOND)
TOY_DESCRIPTION_ID("second", "Toy Save Second");
#else
TOY_DESCRIPTION_ID("save", "Toy Save Twin");
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_registered[0] = host->RegisterSaveData(host->pluginIndex, 0, &LoadData);
	s_registered[1] = host->RegisterSaveData(host->pluginIndex, &SaveData, 0);
	s_registered[2] = host->RegisterSaveData(host->pluginIndex, &SaveData, &LoadData);
	s_registered[3] = host->RegisterSaveData(host->pluginIndex, &SaveData, &LoadData);
	return true;
}

#elif defined(TOY_VALUES)

static CivValue<CvUnit, int> s_kills;
static CivValue<CvUnit, bool> s_veteran;
static CivValue<CvCity, double> s_morale;
static CivValue<CvPlayer, std::string> s_motto;
static CivValue<CvPlot, __int64> s_big;
static CivValue<CvUnit, float> s_speed;
static CivValue<CvUnit, unsigned short> s_short;
static CivValue<CvUnit, unsigned int> s_wide;
static int s_declared[5] = {-2, -2, -2, -2, -2};
static int s_killsWhenReplaced = -1;

TOY_EXPORT int ToyValuesDeclared(int attempt)
{
	if (attempt < 5)
		return s_declared[attempt];
	CivValue<CvUnit, int> late;
	return late.Declare(s_host, "Late", 0) ? 1 : 0;
}

TOY_EXPORT bool ToyValuesSetKills(const void* unit, int kills)
{
	return s_kills.Set(static_cast<const CvUnit*>(unit), kills);
}

TOY_EXPORT int ToyValuesKillsWhenReplaced()
{
	return s_killsWhenReplaced;
}

TOY_EXPORT void ToyValuesSetWide(const void* unit, unsigned int n)
{
	s_wide.Set(static_cast<const CvUnit*>(unit), n);
}

TOY_EXPORT unsigned int ToyValuesWide(const void* unit)
{
	return s_wide.Get(static_cast<const CvUnit*>(unit));
}

static void HeardUnitReplaced(int, int, CvUnit* newUnit)
{
	s_killsWhenReplaced = s_kills.Get(newUnit);
}

TOY_EXPORT int ToyValuesKills(const void* unit)
{
	return s_kills.Get(static_cast<const CvUnit*>(unit));
}

TOY_EXPORT void ToyValuesSetVeteran(const void* unit, bool veteran)
{
	s_veteran.Set(static_cast<const CvUnit*>(unit), veteran);
}

TOY_EXPORT bool ToyValuesVeteran(const void* unit)
{
	return s_veteran.Get(static_cast<const CvUnit*>(unit));
}

TOY_EXPORT void ToyValuesSetMorale(const void* city, double morale)
{
	s_morale.Set(static_cast<const CvCity*>(city), morale);
}

TOY_EXPORT double ToyValuesMorale(const void* city)
{
	return s_morale.Get(static_cast<const CvCity*>(city));
}

TOY_EXPORT void ToyValuesSetMotto(const void* player, const char* motto)
{
	s_motto.Set(static_cast<const CvPlayer*>(player), motto);
}

TOY_EXPORT std::string ToyValuesMotto(const void* player)
{
	return s_motto.Get(static_cast<const CvPlayer*>(player));
}

TOY_EXPORT void ToyValuesSetBig(const void* plot, __int64 big)
{
	s_big.Set(static_cast<const CvPlot*>(plot), big);
}

TOY_EXPORT __int64 ToyValuesBig(const void* plot)
{
	return s_big.Get(static_cast<const CvPlot*>(plot));
}

TOY_EXPORT void ToyValuesSetSpeed(const void* unit, float speed)
{
	s_speed.Set(static_cast<const CvUnit*>(unit), speed);
}

TOY_EXPORT float ToyValuesSpeed(const void* unit)
{
	return s_speed.Get(static_cast<const CvUnit*>(unit));
}

TOY_EXPORT void ToyValuesSetShort(const void* unit, unsigned short n)
{
	s_short.Set(static_cast<const CvUnit*>(unit), n);
}

TOY_EXPORT unsigned short ToyValuesShort(const void* unit)
{
	return s_short.Get(static_cast<const CvUnit*>(unit));
}

static int Seven()
{
	return 7;
}

static int Doubled(int n)
{
	return n * 2;
}

static int Digits2(int a, int b)
{
	return a * 10 + b;
}

static int Digits3(int a, int b, int c)
{
	return a * 100 + b * 10 + c;
}

static int Digits4(int a, int b, int c, int d)
{
	return a * 1000 + b * 100 + c * 10 + d;
}

static void Greet(const char* who)
{
	char line[128];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "hello %s", who);
	s_host->Log(s_host->pluginIndex, line);
}

static int Crash(int)
{
	volatile int* nowhere = 0;
	return *nowhere;
}

static int s_published[3] = {-2, -2, -2};

TOY_EXPORT int ToyValuesPublished(int attempt)
{
	return attempt < 3 ? s_published[attempt] : -2;
}

TOY_EXPORT int ToyValuesPublishLate()
{
	return CivPublishFunction(s_host, "Late", &Doubled);
}

TOY_DESCRIPTION_ID("values", "Toy Values");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivPublishFunction(host, "Seven", &Seven);
	CivPublishFunction(host, "Doubled", &Doubled);
	CivPublishFunction(host, "Digits2", &Digits2);
	CivPublishFunction(host, "Digits3", &Digits3);
	CivPublishFunction(host, "Digits4", &Digits4);
	CivPublishFunction(host, "Greet", &Greet);
	CivPublishFunction(host, "Crash", &Crash);
	s_published[0] = CivPublishFunction(host, "Doubled", &Digits4);
	s_published[1] = CivPublishFunction(host, "", &Doubled);
	s_published[2] = host->PublishFunction(host->pluginIndex, "Nothing", "int __cdecl(int)", 0);
	s_kills.Declare(host, "Kills", 0, CIV_VALUE_PUBLISHED | CIV_VALUE_CARRIES_OVER);
	s_veteran.Declare(host, "Veteran", false);
	s_morale.Declare(host, "Morale", 100.0, CIV_VALUE_CARRIES_OVER);
	s_motto.Declare(host, "Motto", "none yet", CIV_VALUE_PUBLISHED);
	s_big.Declare(host, "Big", 5000000000LL);
	s_speed.Declare(host, "Speed", 1.5f);
	s_short.Declare(host, "Short", 7);
	s_wide.Declare(host, "Wide", 0);
	CivValue<CvUnit, int> again;
	s_declared[0] = again.Declare(host, "Kills", 0) ? 1 : 0;
	s_declared[1] = again.Declare(host, "", 0) ? 1 : 0;
	s_declared[2] = host->DeclareValue(host->pluginIndex, 9, CIV_VALUE_INT, "Odd kind", 0, 0);
	s_declared[3] = host->DeclareValue(host->pluginIndex, CIV_ON_UNIT, 9, "Odd type", 0, 0);
	s_declared[4] = host->DeclareValue(host->pluginIndex, CIV_ON_UNIT, CIV_VALUE_INT, "Odd flags", 64, 0);
	RegisterHand(CIV_HAND_UNIT_REPLACED, (void*)&HeardUnitReplaced);
	return true;
}

#elif defined(TOY_VALUES_READER)

// Toy Values comes from this mod in the tests.
static const char* const kValuesMod = "{VALUES}";
static CivValue<CvUnit, int> s_kills;
static CivValue<CvPlayer, std::string> s_motto;
static int s_found[8] = {-2, -2, -2, -2, -2, -2, -2, -2};
static CivFunction<int ()> s_seven;
static CivFunction<int (int)> s_doubled;
static CivFunction<int (int, int)> s_digits2;
static CivFunction<int (int, int, int)> s_digits3;
static CivFunction<int (int, int, int, int)> s_digits4;
static CivFunction<void (const char*)> s_greet;
static CivFunction<int (int)> s_crash;
static CivFunction<int (int)> s_neverFound;
static int s_foundFunctions[3] = {-2, -2, -2};

// Compiles the forms no test calls, so a mistake in CivPluginApi.h shows here before a plugin author meets it.
template class CivFunction<void ()>;
template class CivFunction<void (int, int)>;
template class CivFunction<void (int, int, int)>;
template class CivFunction<void (int, int, int, int)>;

TOY_EXPORT int ToyReaderFunctionFound(int attempt)
{
	return attempt < 3 ? s_foundFunctions[attempt] : -2;
}

TOY_EXPORT bool ToyReaderFinds(const char* modId, const char* pluginId, const char* name)
{
	CivFunction<int (int)> function;
	return function.Find(s_host, modId, pluginId, name);
}

TOY_EXPORT int ToyReaderDoubled(int n, bool* called)
{
	return s_doubled.Call(n, called);
}

TOY_EXPORT int ToyReaderDigits(int count)
{
	switch (count)
	{
	case 0:
		return s_seven.Call();
	case 2:
		return s_digits2.Call(1, 2);
	case 3:
		return s_digits3.Call(1, 2, 3);
	case 4:
		return s_digits4.Call(1, 2, 3, 4);
	}
	return -2;
}

TOY_EXPORT void ToyReaderGreet(const char* who)
{
	s_greet.Call(who);
}

TOY_EXPORT int ToyReaderCrash(bool* called)
{
	return s_crash.Call(1, called);
}

TOY_EXPORT int ToyReaderCallUnfound(bool* called)
{
	return s_neverFound.Call(1, called);
}

TOY_EXPORT bool ToyReaderFindDoubledNow()
{
	return s_doubled.Find(s_host, kValuesMod, "values", "Doubled");
}

static void CallDoubledOnShutdown()
{
	bool called = false;
	s_doubled.Call(1, &called);
	s_host->Log(s_host->pluginIndex, called ? "Doubled ran while shutting down" : "Doubled did not run while shutting down");
}

TOY_EXPORT int ToyReaderFound(int attempt)
{
	return attempt < 8 ? s_found[attempt] : -2;
}

TOY_EXPORT int ToyReaderKills(const void* unit)
{
	return s_kills.Get(static_cast<const CvUnit*>(unit));
}

TOY_EXPORT bool ToyReaderSetKills(const void* unit, int kills)
{
	return s_kills.Set(static_cast<const CvUnit*>(unit), kills);
}

TOY_EXPORT std::string ToyReaderMotto(const void* player)
{
	return s_motto.Get(static_cast<const CvPlayer*>(player));
}

TOY_EXPORT int ToyReaderReadInt(int value, const void* unit)
{
	return s_host->GetIntValue(s_host->pluginIndex, value, unit);
}

TOY_DESCRIPTION("Toy Reader");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_ownShutdown = &CallDoubledOnShutdown;
	s_found[0] = s_kills.Find(host, kValuesMod, "values", "Kills") ? 1 : 0;
	s_found[1] = s_motto.Find(host, kValuesMod, "values", "Motto") ? 1 : 0;
	CivValue<CvCity, double> morale;
	s_found[2] = morale.Find(host, kValuesMod, "values", "Morale") ? 1 : 0;
	CivValue<CvUnit, double> wrongType;
	s_found[3] = wrongType.Find(host, kValuesMod, "values", "Kills") ? 1 : 0;
	CivValue<CvCity, int> wrongKind;
	s_found[4] = wrongKind.Find(host, kValuesMod, "values", "Kills") ? 1 : 0;
	CivValue<CvUnit, long> sameStorage;
	s_found[5] = sameStorage.Find(host, kValuesMod, "values", "Kills") ? 1 : 0;
	CivValue<CvUnit, int> otherPlugin;
	s_found[6] = otherPlugin.Find(host, kValuesMod, "OTHER", "Kills") ? 1 : 0;
	s_found[7] = otherPlugin.Find(host, "{OTHER}", "values", "Kills") ? 1 : 0;
	const bool all = s_seven.Find(host, kValuesMod, "values", "Seven") && s_doubled.Find(host, kValuesMod, "values", "Doubled")
		&& s_digits2.Find(host, kValuesMod, "values", "Digits2") && s_digits3.Find(host, kValuesMod, "values", "Digits3")
		&& s_digits4.Find(host, kValuesMod, "values", "Digits4") && s_greet.Find(host, kValuesMod, "values", "Greet")
		&& s_crash.Find(host, kValuesMod, "values", "Crash");
	s_foundFunctions[0] = all ? 1 : 0;
	CivFunction<long (int)> otherType;
	s_foundFunctions[1] = otherType.Find(host, kValuesMod, "values", "Doubled") ? 1 : 0;
	CivFunction<int (int)> missing;
	s_foundFunctions[2] = missing.Find(host, kValuesMod, "values", "Missing") ? 1 : 0;
	return true;
}

#elif defined(TOY_KEPT_CALLER)

static CivFunction<int (int)> s_doubled;

TOY_EXPORT int ToyKeptCallerDoubled(bool* called)
{
	return s_doubled.Call(21, called);
}

TOY_DESCRIPTION("Toy Kept Caller");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_doubled.Find(host, "{VALUES}", "values", "Doubled");
	return true;
}

#elif defined(TOY_ALL_LOADED)

static CivFunction<int (int)> s_doubled;
static int s_results[4] = {-2, -2, -2, -2};

TOY_EXPORT int ToyAllLoadedResult(int which)
{
	return which >= 0 && which < 4 ? s_results[which] : -2;
}

TOY_EXPORT int ToyAllLoadedDoubled(int n, bool* called)
{
	return s_doubled.Call(n, called);
}

TOY_EXPORT bool ToyAllLoadedFinds(const char* modId, const char* pluginId, const char* name)
{
	CivFunction<int (int)> function;
	CivValue<CvUnit, int> value;
	return function.Find(s_host, modId, pluginId, name) || value.Find(s_host, modId, pluginId, name);
}

TOY_DESCRIPTION("Toy All Loaded");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_results[0] = s_doubled.Find(host, "{VALUES}", "values", "Doubled") ? 1 : 0;
	return true;
}

TOY_EXPORT bool CivPluginAllLoaded(const CivHostInfo* host)
{
	s_results[1] = s_doubled.Find(host, "{VALUES}", "values", "Doubled") ? 1 : 0;
	s_results[2] = CivRegisterReplace<CivHooks::FakeUnit_notify>(host, &ReplaceNothing);
	CivFunction<int (int)> declinersDoubled;
	s_results[3] = declinersDoubled.Find(host, "{DECLINE}", "Toy Decline All Loaded", "Doubled") ? 1 : 0;
	return true;
}

#elif defined(TOY_FUNCTION_TWIN)

static int Tripled(int n)
{
	return n * 3;
}

TOY_DESCRIPTION_ID("values", "Toy Function Twin");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivPublishFunction(host, "Tripled", &Tripled);
	return true;
}

#elif defined(TOY_DEPENDS) || defined(TOY_DEPENDS_MISSING) || defined(TOY_DEPENDS_ON_FAULT) || defined(TOY_CONFLICTS) \
	|| defined(TOY_EVENT) || defined(TOY_EVENT_TWIN) || defined(TOY_EVENT_RESERVED) || defined(TOY_DEPENDS_ON_DEPENDENT) \
	|| defined(TOY_DEPENDS_ON_KEPT) || defined(TOY_LOOP_A) || defined(TOY_LOOP_B) || defined(TOY_DEPENDS_ON_FAULTER) \
	|| defined(TOY_DEPENDS_THROUGH_DECLINER)

#if defined(TOY_DEPENDS)
TOY_DESCRIPTION("Toy Depends") CIV_DEPENDS_ON("", "Toy Second");
#elif defined(TOY_DEPENDS_MISSING)
TOY_DESCRIPTION("Toy Depends Missing") CIV_DEPENDS_ON("{NOWHERE}", "Toy Ghost");
#elif defined(TOY_DEPENDS_ON_FAULT)
TOY_DESCRIPTION("Toy Depends On Fault") CIV_DEPENDS_ON("", "Toy Fault");
#elif defined(TOY_CONFLICTS)
TOY_DESCRIPTION("Toy Conflicts") CIV_CONFLICTS_WITH("", "Toy Second");
#elif defined(TOY_EVENT)
TOY_DESCRIPTION("Toy Event") CIV_FIRES_EVENT("ToyEvent");
#elif defined(TOY_EVENT_TWIN)
TOY_DESCRIPTION("Toy Event Twin") CIV_FIRES_EVENT("ToyEvent");
#elif defined(TOY_DEPENDS_ON_DEPENDENT)
TOY_DESCRIPTION("Toy Depends On Dependent") CIV_DEPENDS_ON("", "Toy Depends On Fault");
#elif defined(TOY_DEPENDS_ON_KEPT)
TOY_DESCRIPTION("Toy Depends On Kept") CIV_DEPENDS_ON("", "Toy Kept");
#elif defined(TOY_DEPENDS_THROUGH_DECLINER)
TOY_DESCRIPTION("Toy Depends Through Decliner") CIV_DEPENDS_ON("", "Toy Depends On Decliner");
#elif defined(TOY_DEPENDS_ON_FAULTER)
TOY_DESCRIPTION("Toy Depends On Faulter") CIV_DEPENDS_ON("", "Toy Fault All Loaded");
#elif defined(TOY_LOOP_A)
TOY_DESCRIPTION("Toy Loop A") CIV_DEPENDS_ON("", "Toy Loop B");
#elif defined(TOY_LOOP_B)
TOY_DESCRIPTION("Toy Loop B") CIV_DEPENDS_ON("", "Toy Loop A");
#elif defined(TOY_EVENT_RESERVED)
TOY_DESCRIPTION("Toy Event Reserved") CIV_FIRES_EVENT("FakeUnitPromoted");
#else
#error Give the TOY_* variant its description here.
#endif

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	host->Log(host->pluginIndex, "a declaring toy ran");
	return true;
}

#elif defined(TOY_DEPENDS_ON_DECLINER)

static CivFunction<int (int)> s_declinersDoubled;

static void CallDeclinersDoubled()
{
	bool called = false;
	const int result = s_declinersDoubled.Call(4, &called);
	s_host->Log(s_host->pluginIndex,
		called && result == 20 ? "the decliner's Doubled ran while shutting down" : "the decliner's Doubled did not run while shutting down");
}

TOY_DESCRIPTION("Toy Depends On Decliner") CIV_DEPENDS_ON("", "Toy Decline All Loaded");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	s_declinersDoubled.Find(host, "", "Toy Decline All Loaded", "Doubled");
	s_ownShutdown = &CallDeclinersDoubled;
	return true;
}

#elif defined(TOY_DEPENDS_CALLS_CRASH)

TOY_DESCRIPTION("Toy Depends Calls Crash") CIV_DEPENDS_ON("", "values");

TOY_EXPORT bool CivPluginEntry(const CivHostInfo* host)
{
	s_host = host;
	CivFunction<int (int)> crash;
	bool called = false;
	if (crash.Find(host, "{VALUES}", "values", "Crash"))
		crash.Call(1, &called);
	return true;
}

#elif defined(TOY_NO_ENTRY)

TOY_DESCRIPTION("Toy No Entry");

TOY_EXPORT int NotAPlugin()
{
	return 0;
}

#else
#error Define one TOY_* variant.
#endif
