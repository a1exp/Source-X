#include <doctest/doctest.h>
#include "../../src/common/CScript.h"
#include "../../src/game/CWorld.h"
#include "../../src/game/CServer.h"
#include "../../src/game/CServerConfig.h"
#include "../../src/game/chars/CChar.h"
#include "../../src/game/chars/CCharBase.h"
#include "../../src/game/items/CItem.h"
#include "../../src/game/items/CItemBase.h"
#include "../../src/game/uo_files/uofiles_enums_creid.h"
#include "../../src/game/uo_files/uofiles_enums_itemid.h"

// The unit of the timers read from a worldsave depends on the build that wrote it (PREVBUILD):
//  - no PREVBUILD (0.56 series) or X builds before 2866: TIMER, in seconds;
//  - X builds from 2866 to 4147: TIMER, in milliseconds;
//  - X builds from 4148: TIMERMS, in milliseconds.

namespace
{
    // Without scripts, the char needs a definition.
    CREID_TYPE GetTestCharDef()
    {
        const CResourceID rid(RES_CHARDEF, CREID_MAN);
        if (g_Cfg.m_ResHash.FindKey(rid) == sl::scont_bad_index())
            g_Cfg.m_ResHash.AddSortKey(rid, new CCharBase(CREID_MAN));
        return CREID_MAN;
    }

    struct TestChar : public CChar
    {
        TestChar() : CTimedObject(PROFILE_CHARS), CChar(GetTestCharDef()) {}    // CTimedObject is a virtual base.
    };

    CItemBase* GetTestItemDef()
    {
        static CItemBase* pDef = new CItemBase(ITEMID_GOLD_C1);
        return pDef;
    }

    // An item not placed in the world, as when its TIMER is read from a worldsave (before P or CONT).
    struct TestItem : public CItem
    {
        TestItem() : CTimedObject(PROFILE_ITEMS), CItem(ITEMID_GOLD_C1, GetTestItemDef()) {}
    };

    struct ServerStateScope
    {
        const ServMode prevMode = g_Serv.GetServerMode();
        const int iPrevBuild = g_World.m_iPrevBuild;
        ~ServerStateScope()
        {
            g_Serv.SetServerMode(prevMode);
            g_World.m_iPrevBuild = iPrevBuild;
        }
    };

    // The remaining seconds of an object which had this line in a worldsave written by the given build.
    template <class T>
    int64 LoadObjTimer(ServMode mode, int iBuild, lpctstr ptcKey, lpctstr ptcVal)
    {
        const ServerStateScope state;
        g_Serv.SetServerMode(ServMode::Run);    // To get a UID.
        T obj;

        g_World.m_iPrevBuild = iBuild;
        g_Serv.SetServerMode(mode);
        CScript s(ptcKey, ptcVal);
        CHECK(obj.r_LoadVal(s));
        const int64 iSeconds = obj.GetTimerSAdjusted();

        g_Serv.SetServerMode(ServMode::Run);
        obj.SetTimeout(-1);
        return iSeconds;
    }

    // Chars and items must give the same result.
    int64 LoadTimer(ServMode mode, int iBuild, lpctstr ptcKey, lpctstr ptcVal)
    {
        const int64 iChar = LoadObjTimer<TestChar>(mode, iBuild, ptcKey, ptcVal);
        const int64 iItem = LoadObjTimer<TestItem>(mode, iBuild, ptcKey, ptcVal);
        CHECK(iChar == iItem);
        return iItem;
    }
}

TEST_CASE("Worldsave timers: TIMER in seconds, 0.56 series and X builds before 2866")
{
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 0, "TIMER", "300") == 300);
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 2865, "TIMER", "300") == 300);
}

TEST_CASE("Worldsave timers: TIMER in milliseconds, X builds from 2866 to 4147")
{
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 2866, "TIMER", "300000") == 300);
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 3679, "TIMER", "300000") == 300);
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 4147, "TIMER", "300000") == 300);
}

TEST_CASE("Worldsave timers: TIMERMS, X builds from 4148")
{
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 4148, "TIMERMS", "300000") == 300);
}

TEST_CASE("Worldsave timers: TIMER set by a script is in seconds")
{
    CHECK(LoadTimer(ServMode::Run, 3679, "TIMER", "300") == 300);
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 4148, "TIMER", "300") == 300);
    // Resync after loading an old worldsave: the build of the save doesn't matter anymore.
    CHECK(LoadTimer(ServMode::ResyncLoad, 3679, "TIMER", "300") == 300);
}

TEST_CASE("Worldsave timers: an elapsed TIMER is loaded as an elapsed TIMERMS")
{
    // Not compared with 0: when this case runs alone the world clock is at 0, and a timeout at 0 is the same as no timer.
    const int64 iExpected = LoadTimer(ServMode::StartupLoadingSaves, 4148, "TIMERMS", "0");
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 0, "TIMER", "0") == iExpected);
    CHECK(LoadTimer(ServMode::StartupLoadingSaves, 3679, "TIMER", "0") == iExpected);
}
