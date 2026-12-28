package com.ffxandroid.ggd;

import android.content.Context;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.Map;

/** Both games' achievements: Steam's name for each, its title, and what it asks for in our own words.
 *  The game decides when one is earned; ffx_steam.c writes it down in the game folder. */
final class Achievements {
    static final String MESSAGES = "earned_messages";
    /** The message on the panel when one is earned: 0 on, 1 short, 2 off. */
    static int messages(android.content.Context c) { return c.getSharedPreferences(StartActivity.PREFS, 0).getInt(MESSAGES, 0); }

    /* { Steam's name, title, what for }; a * keeps a story secret until it is earned */
    static final String[][] FFX = {
        { "ACH_COMPLETION_OF_FFX", "Completion of FFX", "Earn every other FFX achievement" },
        { "ACH_SPEAKING_IN_TONGUES", "Speaking in Tongues", "Pick up an Al Bhed Primer" },
        { "ACH_TEAMWORK_OF_FFX", "Teamwork!", "Win a game of blitzball" },
        { "ACH_THE_RIGHT_TING", "The Right Thing", "Finish the trials in Besaid's temple" },
        { "ACH_A_TALENT_FOR_ACQUISITION", "A Talent for Acquisition", "Steal 200 times with Rikku" },
        { "ACH_ALL_TOGETHER", "All Together", "*Bring the whole party together" },
        { "ACH_HEARTSTRINGS", "Heartstrings", "*See the underwater date" },
        { "ACH_SHOW_OFF", "Show Off!", "Win a blitzball tournament" },
        { "ACH_STRIKER", "Striker", "Learn the Jecht Shot" },
        { "ACH_CHOCOBO_LICENSE", "Chocobo License", "Finish every chocobo training course" },
        { "ACH_OVERCOMING_THE_PAST", "Overcoming the Past", "*Beat Yunalesca" },
        { "ACH_THE_DESTINATION_OF_HATRED", "The Destination of Hatred", "*Beat Seymour Omnis" },
        { "ACH_LIGHTNING_DANCER", "Lightning Dancer", "Dodge 200 bolts in a row and take the prize" },
        { "ACH_FEEL_THE_PAIN", "Feel the Pain", "*Get Anima" },
        { "ACH_IT_ALL_ABOUT_THE_MONEY", "It's All About the Money", "*Get Yojimbo" },
        { "ACH_DELTA_ATTACK", "Delta Attack!", "*Get the Magus Sisters" },
        { "ACH_THEATER_ENTHUSIAST", "Theater Enthusiast", "Buy every sphere at Luca's theater" },
        { "ACH_CHOCOBO_RIDER", "Chocobo Rider", "Beat the catcher chocobo with a time of 0:0:0" },
        { "ACH_POWER_STRIKE", "Power Strike", "Deal 9,999 damage in one hit" },
        { "ACH_UNDER_THE_TABLE", "Under the Table", "Spend 100,000 gil on bribes" },
        { "ACH_MESSENGER_FROM_THE_PAST", "Messenger from the Past", "Find all of Jecht's Spheres" },
        { "ACH_MEGA_STRIKE", "Mega Strike", "Deal 99,999 damage in one hit" },
        { "ACH_CHOCOBO_MASTER", "Chocobo Master", "Win at Remiem with all five treasure chests" },
        { "ACH_SPHERE_MASTER", "Sphere Master", "Fill one character's Sphere Grid" },
        { "ACH_BLITZBALL_MASTER", "Blitzball Master", "Unlock all of Wakka's slot reels" },
        { "ACH_LEARNING", "Learning!", "Learn every enemy ability" },
        { "ACH_SUMMON_MASTER", "Summon Master", "Get every aeon" },
        { "ACH_WEAPON_MASTER", "Weapon Master", "Get every celestial weapon" },
        { "ACH_MASTER_LINGUIST", "Master Linguist", "Find all 26 Al Bhed Primers" },
        { "ACH_PERFECT_SPHERE_MASTER", "Perfect Sphere Master", "Fill everyone's Sphere Grid" },
        { "ACH_PERSEVERANCE", "Perseverance", "Beat Penance" },
        { "ACH_OVERCOMING_THE_NEMESIS", "Overcoming the Nemesis", "Beat Nemesis" },
        { "ACH_THE_ETERNAL_CALM", "The Eternal Calm", "*Beat Yu Yevon" },
        { "ACH_A_JOURNEY_CATALYST", "A Journey's Catalyst", "*Watch Eternal Calm" },
    }, FFX2 = {
        { "ACH_COMPLETION_OF_FFX2", "Completion of FFX-2", "Earn every other FFX-2 achievement" },
        { "ACH_DRESSED_FOR_THE_OCCASION", "Dressed for the Occasion", "Change all three girls' dresspheres in one battle" },
        { "ACH_SPECIALTY", "Specialty", "Get a special dressphere" },
        { "ACH_GOOD_LISTENER", "Good Listener", "Hear every one of Maechen's stories" },
        { "ACH_TRICKY_TRAPPER", "Tricky Trapper", "Help Clasko catch a chocobo before Chapter 3 ends" },
        { "ACH_ZEROED_OUT", "Zeroed Out", "*Beat YSLS-Zero" },
        { "ACH_DEFEAT_OLD_FRIEND", "Defeating an Old Friend", "*Beat Bahamut" },
        { "ACH_DOUSING_FIRE", "Dousing the Fire", "*Beat Zalamander" },
        { "ACH_SPHERE_BREAKER", "Sphere Breaker", "Win 10 games of Sphere Break" },
        { "ACH_ALCHEMIST", "Alchemist", "Use Mix 30 times" },
        { "ACH_LEARNER", "Learner", "Learn 5 Blue Bullets" },
        { "ACH_MILLIONAIRE", "Millionaire", "Pay off O'aka's debt" },
        { "ACH_TEAMWORK_OF_FFX2", "Teamwork!", "Win a game of blitzball" },
        { "ACH_EXCELLENT_NEGOTIATOR", "Excellent Negotiator", "Use Bribe 30 times" },
        { "ACH_COMPLETE_ABILITY", "Complete Ability", "Learn everything one dressphere has" },
        { "ACH_GAMBLES_DREAM", "Gambler's Dream", "Roll the same number on all the dice" },
        { "ACH_LIFETIME_SUPPORT", "Lifetime Support", "See one fiend's tale to its end" },
        { "ACH_COMPLETE_EPISODE", "Complete Episode", "Get an Episode Complete in Chapter 5" },
        { "ACH_TREASURE_HUNTER", "Treasure Hunter", "Open the Ribbon chest under Bevelle" },
        { "ACH_GUNNER", "The Gunner", "Reach the top level in Gunner's Gauntlet" },
        { "ACH_FULL_CHAIN", "Full Chain", "Make a chain of 99 hits" },
        { "ACH_OVERKILL", "Overkill", "Deal 99,999 damage in one hit" },
        { "ACH_CHOCOBO_WHISPERER", "Chocobo Whisperer", "Catch the Amazing Chocobo" },
        { "ACH_DRESSY", "Sphere Hunter", "Get every dressphere" },
        { "ACH_DANCING_QUEEN", "Dancing Queen", "Get Magical Dancer, Vol. II" },
        { "ACH_MONSTER_MASTER", "Monster Master", "Fill Shinra's bestiary" },
        { "ACH_CUTTING_THE_STRINGS", "Founder", "*Beat Trema" },
        { "ACH_MACHINE_OF_WAR", "Machine of War", "*Beat Vegnagun" },
        { "ACH_SWEET_PERFECTION", "Sweet Perfection", "Reach 100% of the story" },
        { "ACH_JUST_STARTING", "Just Starting", "Reach floor 10 of the Iutycyr Tower" },
        { "ACH_STILL_A_WAYS", "Still a Ways", "Beat the boss on floor 20 of the tower" },
        { "ACH_MIDWAY_THROUGH", "Midway Through", "Beat the boss on floor 40 of the tower" },
        { "ACH_ALMOST_THERE", "Almost There", "Beat the boss on floor 60 of the tower" },
        { "ACH_SECRET_ROOM", "Tonberry's Treasure", "Take the treasure from the Tonberry's room" },
        { "ACH_GIANT_TOWER", "Giant Tower", "Beat the boss on floor 80 of the tower" },
    };

    static String[][] of(Games.Game g) { return g == Games.FFX2 ? FFX2 : FFX; }

    static int count() { return FFX.length + FFX2.length; }

    static String[] byName(String name) {
        for (String[][] l : new String[][][] { FFX, FFX2 }) for (String[] a : l) if (a[0].equals(name)) return a;
        return null;
    }

    static String what(String[] a, boolean earned) {
        return !a[2].startsWith("*") ? a[2] : earned ? a[2].substring(1) : "A story secret. Keep playing.";
    }

    /** The earned ones and when (seconds since 1970). */
    static Map<String, Long> earned(Context c, Games.Game g) {
        Map<String, Long> r = new HashMap<>();
        File f = new File(Games.folder(c), g == Games.FFX2 ? "achievements_FFX-2.txt" : "achievements_FFX.txt");
        if (!f.isFile()) return r;
        try {
            for (String l : Files.readAllLines(f.toPath(), StandardCharsets.UTF_8)) {
                String[] p = l.trim().split(" ");
                if (byName(p[0]) == null) continue;
                long t = 0;
                try { if (p.length > 1) t = Long.parseLong(p[1]); } catch (NumberFormatException e) { /* no time */ }
                r.putIfAbsent(p[0], t);
            }
        } catch (java.io.IOException | java.io.UncheckedIOException e) { /* as if none */ }
        return r;
    }

    private Achievements() {}
}
