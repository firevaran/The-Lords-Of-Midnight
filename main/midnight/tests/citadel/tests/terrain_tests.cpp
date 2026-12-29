//
//  terrain_tests.cpp
//  citadel
//
#include "../../steps/tme_steps.h"
#include "../../steps/map_steps.h"
#include "../../../Source/system/helpmanager.h"
#include "../../../Source/tme/baseinc/regiment_turn_processor.h"
#include "../../../Source/tme/scenarios/citadel/citadel_processor_quest.h"

#include <filesystem>
#include <fstream>
#include <set>

namespace {

    const mxgridref DOCK_MAINLAND(211,84);
    const mxgridref DOCK_ARUNGOR(215,88);
    const mxgridref DOCK_NORTH_SHORE(37,59);
    const mxgridref DOCK_IMMIEL(44,66);

    const mxgridref OPEN_GROUND(100,100);
    const mxgridref NEXT_TO_OPEN_GROUND(101,100);

    citadel_x* Citadel()
    {
        return static_cast<citadel_x*>(tme::mx->scenario);
    }

    std::set<mxterrain_t> TerrainsOnTheMap()
    {
        std::set<mxterrain_t> terrains;
        for ( auto [loc, sqr] : tme::mx->gamemap->Locations() )
            terrains.insert((mxterrain_t)sqr.terrain);
        return terrains;
    }

    std::vector<u32> MarchingCosts(mxrace_t race, const std::vector<mxterrain_t>& terrains)
    {
        std::vector<u32> costs;
        for ( auto terrain : terrains )
            costs.push_back(tme::mx->scenario->TerrainMovementModifier(race, terrain));
        return costs;
    }

    mxcharacter* LordFacing(mxterrain_t ahead, mxterrain_t standingOn = TN_PLAINS3)
    {
        auto lord = TMEStep::PlaceLordAt(TMEStep::ch_rorthron, OPEN_GROUND, DR_EAST);
        MapStep::ResetLocation(OPEN_GROUND, standingOn);
        MapStep::ResetLocation(NEXT_TO_OPEN_GROUND, ahead);
        return lord;
    }

    s32 TimeToEnter(mxterrain_t terrain)
    {
        auto lord = LordFacing(terrain);
        REQUIRE( lord->Cmd_MoveForward() == MX_OK );
        return sv_time_dawn - (s32)lord->time;
    }

    mxcharacter* LordOnDock(LPCSTR name, mxgridref dock, mxdir_t looking)
    {
        REQUIRE( tme::mx->gamemap->GetAt(dock).terrain == TN_DOCK );
        auto lord = GetCharacter(name);
        lord->Location(dock);
        lord->looking = looking;
        lord->time = (mxtime_t)sv_time_dawn;
        lord->energy = 100;
        return lord;
    }

    mxregiment* ArmyOnDock(mxgridref dock, const mxstronghold* target)
    {
        auto regiment = tme::mx->objRegiments[0];
        regiment->Total(1000);
        regiment->Location(dock);
        regiment->Orders(OD_GOTO);
        regiment->TargetId(mxentity::SafeIdt(target));
        regiment->Delay(0);
        return regiment;
    }

    s32 CostOfTheWay(const mxitem* walker, mxgridref from, mxgridref to)
    {
        return Citadel()->StepsFrom(to, walker)[from.y * tme::mx->gamemap->Size().cx + from.x];
    }

    std::pair<s32,s32> TimeAndEnergyOfAStep(LPCSTR name, bool riding)
    {
        auto lord = GetCharacter(name);
        lord->Location(mxgridref(60,100));
        lord->looking = DR_EAST;
        lord->time = (mxtime_t)sv_time_dawn;
        lord->energy = 100;
        if ( riding )
            lord->Flags().Set(cf_riding);
        else
            lord->Flags().Reset(cf_riding);
        REQUIRE( lord->Cmd_MoveForward() == MX_OK );
        return { sv_time_dawn - (s32)lord->time, 100 - (s32)lord->energy };
    }
}

SCENARIO("Every terrain on the Citadel's map has a name and a help text")
{
    GIVEN("a new story")
    {
        TMEStep::NewStory();

        WHEN("the terrains on its map are collected")
        {
            auto terrains = TerrainsOnTheMap();

            THEN("the new hills and the docks are among them")
            {
                REQUIRE( terrains.count(TN_FOOTHILLS_MOUNTAIN) == 1 );
                REQUIRE( terrains.count(TN_HILLS_CRAGGY) == 1 );
                REQUIRE( terrains.count(TN_FOOTHILLS_HILLS) == 1 );
                REQUIRE( terrains.count(TN_DOCK) == 1 );
            }

            THEN("each one has a name")
            {
                for ( auto terrain : terrains ) {
                    CAPTURE( terrain );
                    REQUIRE( !tme::mx->TerrainById(terrain)->Name().empty() );
                }
            }

            THEN("each one has a help text")
            {
                helpmanager help;
                for ( auto terrain : terrains ) {
                    CAPTURE( terrain );
                    REQUIRE_FALSE( help.isShown((helpid_t)(HELP_NONE+1+(int)terrain)) ); // true when there is no text
                }
            }
        }
    }
}

SCENARIO("The Citadel's hills cost a march what the downs of Midnight cost")
{
    GIVEN("every kind of hill on the map")
    {
        TMEStep::NewStory();
        const std::vector<mxterrain_t> hills = { TN_DOWNS3, TN_HILLS3, TN_FOOTHILLS, TN_FOOTHILLS_MOUNTAIN, TN_HILLS_CRAGGY, TN_FOOTHILLS_HILLS };

        WHEN("the Free march over them")
        {
            auto costs = MarchingCosts(RA_FREE, hills);

            THEN("each one costs a little")
            {
                REQUIRE( costs == std::vector<u32>(hills.size(), 1) );
            }
        }

        WHEN("Boroth's armies march over them")
        {
            auto costs = MarchingCosts(RA_ENEMY, hills);

            THEN("none of them costs anything")
            {
                REQUIRE( costs == std::vector<u32>(hills.size(), 0) );
            }
        }
    }

    GIVEN("a mountain and a plain")
    {
        TMEStep::NewStory();

        WHEN("the Free march over them")
        {
            auto costs = MarchingCosts(RA_FREE, { TN_ICY_MOUNTAIN, TN_PLAINS3 });

            THEN("the mountain is still the hardest and the plain is still free")
            {
                REQUIRE( costs == std::vector<u32>{ 4, 0 } );
            }
        }
    }
}

SCENARIO("Rivers and marshes slow a lord down but a dock does not")
{
    GIVEN("the time a lord needs for a step on the plains")
    {
        TMEStep::NewStory();
        auto plain = TimeToEnter(TN_PLAINS3);

        WHEN("he wades into a river")
        {
            auto river = TimeToEnter(TN_RIVER);

            THEN("it takes him four longer")
            {
                REQUIRE( river == plain + 4 );
            }
        }

        WHEN("he walks into a marsh")
        {
            auto marsh = TimeToEnter(TN_MARSH);

            THEN("it takes him three longer")
            {
                REQUIRE( marsh == plain + 3 );
            }
        }

        WHEN("he steps onto a dock")
        {
            auto dock = TimeToEnter(TN_DOCK);

            THEN("it takes him no longer")
            {
                REQUIRE( dock == plain );
            }
        }
    }
}

SCENARIO("No lord walks into a lake, a bay or the sea")
{
    GIVEN("a lord on land with deep water ahead of him")
    {
        TMEStep::NewStory();
        auto water = GENERATE( TN_LAKE, TN_LAKE3, TN_BAY, TN_SEA );
        CAPTURE( water );
        auto lord = LordFacing(water);

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("he stays on land")
            {
                REQUIRE( result == MX_FAILED );
                REQUIRE( lord->Location() == OPEN_GROUND );
            }
        }
    }

    GIVEN("a lord with a river, a marsh, a dock or the shore of a lake ahead of him")
    {
        TMEStep::NewStory();
        auto terrain = GENERATE( TN_RIVER, TN_MARSH, TN_DOCK, TN_LAKELAND );
        CAPTURE( terrain );
        auto lord = LordFacing(terrain);

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("he gets there")
            {
                REQUIRE( result == MX_OK );
                REQUIRE( lord->Location() == NEXT_TO_OPEN_GROUND );
            }
        }
    }

    GIVEN("a lord an older story left on the water")
    {
        TMEStep::NewStory();
        auto ahead = GENERATE( TN_SEA, TN_PLAINS3 );
        CAPTURE( ahead );
        auto lord = LordFacing(ahead, TN_SEA);

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("he can make his way ashore")
            {
                REQUIRE( result == MX_OK );
                REQUIRE( lord->Location() == NEXT_TO_OPEN_GROUND );
            }
        }
    }
}

SCENARIO("A ferry carries a lord between two docks that face each other")
{
    GIVEN("a lord on a dock, looking across the water to another")
    {
        TMEStep::NewStory();
        auto [dock, looking, farDock] = GENERATE( table<mxgridref, mxdir_t, mxgridref>({
            { DOCK_MAINLAND,    DR_SOUTHEAST, DOCK_ARUNGOR },
            { DOCK_ARUNGOR,     DR_NORTHWEST, DOCK_MAINLAND },
            { DOCK_NORTH_SHORE, DR_SOUTHEAST, DOCK_IMMIEL },
            { DOCK_IMMIEL,      DR_NORTHWEST, DOCK_NORTH_SHORE },
        }));
        CAPTURE( dock.x, dock.y );
        auto lord = LordOnDock("CH_RORTHRON", dock, looking);

        WHEN("he looks ahead")
        {
            auto lookingAt = tme::mx->scenario->FindLookingTowards(dock, looking);

            THEN("he sees the far dock")
            {
                REQUIRE( lookingAt == farDock );
            }
        }

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("he lands on the far dock")
            {
                REQUIRE( result == MX_OK );
                REQUIRE( lord->Location() == farDock );
            }
        }
    }

    GIVEN("a lord on the mainland dock at dawn, with three squares of water to Arungor")
    {
        TMEStep::NewStory();
        auto lord = LordOnDock("CH_RORTHRON", DOCK_MAINLAND, DR_SOUTHEAST);

        WHEN("he sails")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("it takes a step and one more for each square of water")
            {
                REQUIRE( result == MX_OK );
                REQUIRE( (s32)lord->time == sv_time_dawn - 6 - 3 );
            }
        }
    }

    GIVEN("a lord on the mainland dock with a follower")
    {
        TMEStep::NewStory();
        TMEStep::LordHasFollowers("CH_RORTHRON", { "CH_LUXOR" });
        auto lord = LordOnDock("CH_RORTHRON", DOCK_MAINLAND, DR_SOUTHEAST);
        auto follower = LordOnDock("CH_LUXOR", DOCK_MAINLAND, DR_SOUTHEAST);

        WHEN("he sails")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("his follower sails with him")
            {
                REQUIRE( result == MX_OK );
                REQUIRE( follower->Location() == DOCK_ARUNGOR );
            }
        }
    }

    GIVEN("a lord on a dock with no other dock in reach ahead of him")
    {
        TMEStep::NewStory();
        const mxgridref tooFar(78,217);
        REQUIRE( tme::mx->gamemap->GetAt(tooFar).terrain == TN_DOCK );
        auto [dock, looking] = GENERATE( table<mxgridref, mxdir_t>({
            { DOCK_MAINLAND,      DR_EAST },
            { mxgridref(78,179),  DR_SOUTH },
        }));
        CAPTURE( dock.x, dock.y );
        auto lord = LordOnDock("CH_RORTHRON", dock, looking);

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("no ferry takes him")
            {
                REQUIRE( result == MX_FAILED );
                REQUIRE( lord->Location() == dock );
            }
        }
    }

    GIVEN("a lord on the mainland dock and an army on the far one")
    {
        TMEStep::NewStory();
        TMEStep::RegimentAtLocation(DOCK_ARUNGOR);
        auto lord = LordOnDock("CH_RORTHRON", DOCK_MAINLAND, DR_SOUTHEAST);

        WHEN("he looks ahead")
        {
            auto info = lord->GetLocInfo();

            THEN("he can go into battle")
            {
                REQUIRE( info->flags.Is(lif_enterbattle) );
            }
        }

        WHEN("he moves forward")
        {
            auto result = lord->Cmd_MoveForward();

            THEN("the army stops him")
            {
                REQUIRE( result == MX_FAILED );
                REQUIRE( lord->Location() == DOCK_MAINLAND );
            }
        }
    }
}

SCENARIO("Boroth's armies take the ferry")
{
    GIVEN("an army on the mainland dock, ordered to Ashnar on Arungor")
    {
        TMEStep::NewStory();
        auto keep = GetStronghold("SH_CITADEL_ASHNAR");
        auto ashnar = keep->Location();
        auto regiment = ArmyOnDock(DOCK_MAINLAND, keep);

        WHEN("it looks for its next step")
        {
            mxgridref step;
            auto found = Citadel()->RegimentStep(regiment, ashnar, step);

            THEN("that is the dock on Arungor")
            {
                REQUIRE( found );
                REQUIRE( step == DOCK_ARUNGOR );
            }
        }

        WHEN("the way is measured from both docks")
        {
            auto crossing = CostOfTheWay(regiment, DOCK_MAINLAND, ashnar) - CostOfTheWay(regiment, DOCK_ARUNGOR, ashnar);

            THEN("the crossing costs a diagonal step and one more for each square of water")
            {
                auto rinfo = tme::mx->RaceById(regiment->Race());
                REQUIRE( crossing == (s32)rinfo->InitialMovementValue() + (s32)rinfo->DiagonalMovementModifier() + 3 );
            }
        }

        WHEN("it marches for a night")
        {
            tme::mx->gamemap->SetLocationSpecial(ashnar, TRUE);     // the night marks every keep
            RegimentTurnProcessor().Process(regiment);

            THEN("it has crossed to Arungor")
            {
                REQUIRE( regiment->Location() != DOCK_MAINLAND );
                REQUIRE( CostOfTheWay(regiment, regiment->Location(), ashnar) <= CostOfTheWay(regiment, DOCK_ARUNGOR, ashnar) );
            }
        }
    }

    GIVEN("an army on the dock of Arungor, ordered to Maranor")
    {
        TMEStep::NewStory();
        auto keep = GetStronghold("SH_CITADEL_MARANOR");
        auto regiment = ArmyOnDock(DOCK_ARUNGOR, keep);

        WHEN("it looks for its next step")
        {
            mxgridref step;
            auto found = Citadel()->RegimentStep(regiment, keep->Location(), step);

            THEN("that is the dock on the mainland")
            {
                REQUIRE( found );
                REQUIRE( step == DOCK_MAINLAND );
            }
        }
    }
}

SCENARIO("A computer lord takes the ferry on his quest")
{
    GIVEN("a computer lord on the mainland dock with a quest to Ashnar on Arungor")
    {
        TMEStep::NewStory();
        auto keep = GetStronghold("SH_CITADEL_ASHNAR");
        auto ashnar = keep->Location();
        auto lord = static_cast<citadel_character*>(LordOnDock("CH_ANDERLANE", DOCK_MAINLAND, DR_SOUTHEAST));
        lord->energy = 127;
        lord->AssignQuest(QS_GOTO, mxentity::SafeIdt(keep));

        WHEN("he looks for a way")
        {
            auto reachable = Citadel()->Reachable(lord, DOCK_MAINLAND, ashnar);

            THEN("there is one")
            {
                REQUIRE( reachable );
            }
        }

        WHEN("he follows his quest")
        {
            citadel_quest_processor().Process(lord);

            THEN("he has crossed to Arungor")
            {
                REQUIRE( lord->Location() != DOCK_MAINLAND );
                REQUIRE( CostOfTheWay(lord, lord->Location(), ashnar) <= CostOfTheWay(lord, DOCK_ARUNGOR, ashnar) );
            }
        }
    }
}

SCENARIO("Luxor pays for his steps like any other lord")
{
    GIVEN("Luxor and Rorthron, both riding or both on foot")
    {
        TMEStep::NewStory();
        auto riding = GENERATE( true, false );
        CAPTURE( riding );

        WHEN("each takes the same step")
        {
            auto luxor = TimeAndEnergyOfAStep("CH_LUXOR", riding);
            auto rorthron = TimeAndEnergyOfAStep("CH_RORTHRON", riding);

            THEN("it costs them the same time and energy")
            {
                REQUIRE( luxor.first > 0 );
                REQUIRE( luxor == rorthron );
            }
        }
    }

    GIVEN("every lord in the story")
    {
        TMEStep::NewStory();

        WHEN("the races that walk for free are looked for among them")
        {
            std::vector<std::string> walkForFree;
            for ( auto c : tme::mx->objCharacters ) {
                if ( tme::mx->RaceById(static_cast<mxcharacter*>(c)->Race())->MovementMax() <= 0 )
                    walkForFree.push_back(c->Symbol());
            }

            THEN("there are none")
            {
                REQUIRE( walkForFree == std::vector<std::string>{} );
            }
        }
    }
}

SCENARIO("Help already seen in an older story stays seen")
{
    GIVEN("a help file of version 2, which had no ids for the last five terrains")
    {
        auto folder = std::filesystem::path( moonring::mikesingleton()->stories->getFolder(99) );
        std::filesystem::create_directories(folder);
        const s32 saved[] = { 2, 2, HELP_TN_LAKE3, HELP_THINKING-5 };
        std::ofstream(folder / "help", std::ios::binary).write((const char*)saved, sizeof(saved));

        WHEN("it is loaded")
        {
            helpmanager help;
            help.InjectMoonRing(moonring::mikesingleton());
            auto loaded = help.Load(99);
            std::filesystem::remove_all(folder);

            THEN("the help he saw is still marked as seen")
            {
                REQUIRE( loaded );
                REQUIRE( help.isShown(HELP_TN_LAKE3) );
                REQUIRE( help.isShown(HELP_THINKING) );
            }

            THEN("the help he did not see is not")
            {
                REQUIRE( loaded );
                REQUIRE_FALSE( help.isShown(HELP_TN_DOCK) );
                REQUIRE_FALSE( help.isShown(HELP_OVERVIEW_MAP) );
            }
        }
    }
}
