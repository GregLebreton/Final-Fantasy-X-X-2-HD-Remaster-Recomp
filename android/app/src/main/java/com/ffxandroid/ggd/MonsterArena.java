package com.ffxandroid.ggd;

/** Which monsters each area of the Monster Arena wants, by the game's own capture index, and
 *  each one's number in the monster tables (its name is read from the user's files). */
final class MonsterArena {
    static final int[] ID = {
            1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
            27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 44, 45, 46, -1, 50, 52, 54, 55, 56, 57,
            59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 71, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89,
            90, 95, 181, 182, 184, 185, 186, 187, 188, 189, 190, 193, 194, 207, 208, 209, 210, 214, 215,
            216, 217, 218, 219, 220, 223, 224, 239, 240, 242, 244
    };
    static final String[] AREAS = {
            "Besaid", "Kilika", "Mi'ihen Highroad", "Mushroom Rock Road", "Djose Highroad",
            "Thunder Plains", "Macalania", "Bikanel", "Calm Lands", "Stolen Fayth Cavern", "Mt. Gagazet",
            "Sin", "Omega Ruins"
    };
    static final int[][] MONSTERS = {
            { 8, 27, 15, 59 },
            { 21, 30, 61, 38 },
            { 9, 22, 34, 62, 0, 50, 85, 47 },
            { 23, 5, 16, 63, 51, 91, 40 },
            { 10, 28, 31, 17, 1, 79, 83 },
            { 24, 6, 35, 64, 52, 89, 76, 87 },
            { 11, 25, 32, 36, 18, 65, 2, 3, 94, 71 },
            { 12, 29, 53, 41, 42, 88 },
            { 13, 33, 19, 4, 80, 57, 73, 72, 55 },
            { 26, 7, 66, 54, 92, 48, 68, 44, 98 },
            { 14, 37, 20, 86, 39, 49, 58, 84, 69, 60, 45, 46 },
            { 93, 97, 77, 78, 75, 56, 90, 81, 70 },
            { 100, 102, 67, 101, 95, 96, 103, 74, 99, 82 },
    };

    private MonsterArena() { }
}
