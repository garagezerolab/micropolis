/* fileio.cpp
 *
 * Micropolis, Unix Version.  This game was released for the Unix platform
 * in or about 1990 and has been modified for inclusion in the One Laptop
 * Per Child program.  Copyright (C) 1989 - 2007 Electronic Arts Inc.  If
 * you need assistance with this program, you may contact:
 *   http://wiki.laptop.org/go/Micropolis  or email  micropolis@laptop.org.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.  You should have received a
 * copy of the GNU General Public License along with this program.  If
 * not, see <http://www.gnu.org/licenses/>.
 *
 *             ADDITIONAL TERMS per GNU GPL Section 7
 *
 * No trademark or publicity rights are granted.  This license does NOT
 * give you any right, title or interest in the trademark SimCity or any
 * other Electronic Arts trademark.  You may not distribute any
 * modification of this program using the trademark SimCity or claim any
 * affliation or association with Electronic Arts Inc. or its employees.
 *
 * Any propagation or conveyance of this program must include this
 * copyright notice and these terms.
 *
 * If you convey this program (or any modifications of it) and assume
 * contractual liability for the program to recipients of it, you agree
 * to indemnify Electronic Arts for any liability that those contractual
 * assumptions impose on Electronic Arts.
 *
 * You may not misrepresent the origins of this program; modified
 * versions of the program must be marked as such and not identified as
 * the original program.
 *
 * This disclaimer supplements the one included in the General Public
 * License.  TO THE FULLEST EXTENT PERMISSIBLE UNDER APPLICABLE LAW, THIS
 * PROGRAM IS PROVIDED TO YOU "AS IS," WITH ALL FAULTS, WITHOUT WARRANTY
 * OF ANY KIND, AND YOUR USE IS AT YOUR SOLE RISK.  THE ENTIRE RISK OF
 * SATISFACTORY QUALITY AND PERFORMANCE RESIDES WITH YOU.  ELECTRONIC ARTS
 * DISCLAIMS ANY AND ALL EXPRESS, IMPLIED OR STATUTORY WARRANTIES,
 * INCLUDING IMPLIED WARRANTIES OF MERCHANTABILITY, SATISFACTORY QUALITY,
 * FITNESS FOR A PARTICULAR PURPOSE, NONINFRINGEMENT OF THIRD PARTY
 * RIGHTS, AND WARRANTIES (IF ANY) ARISING FROM A COURSE OF DEALING,
 * USAGE, OR TRADE PRACTICE.  ELECTRONIC ARTS DOES NOT WARRANT AGAINST
 * INTERFERENCE WITH YOUR ENJOYMENT OF THE PROGRAM; THAT THE PROGRAM WILL
 * MEET YOUR REQUIREMENTS; THAT OPERATION OF THE PROGRAM WILL BE
 * UNINTERRUPTED OR ERROR-FREE, OR THAT THE PROGRAM WILL BE COMPATIBLE
 * WITH THIRD PARTY SOFTWARE OR THAT ANY ERRORS IN THE PROGRAM WILL BE
 * CORRECTED.  NO ORAL OR WRITTEN ADVICE PROVIDED BY ELECTRONIC ARTS OR
 * ANY AUTHORIZED REPRESENTATIVE SHALL CREATE A WARRANTY.  SOME
 * JURISDICTIONS DO NOT ALLOW THE EXCLUSION OF OR LIMITATIONS ON IMPLIED
 * WARRANTIES OR THE LIMITATIONS ON THE APPLICABLE STATUTORY RIGHTS OF A
 * CONSUMER, SO SOME OR ALL OF THE ABOVE EXCLUSIONS AND LIMITATIONS MAY
 * NOT APPLY TO YOU.
 */

/** @file fileio.cpp */

////////////////////////////////////////////////////////////////////////


#include "stdafx.h"
#include "micropolis.h"


////////////////////////////////////////////////////////////////////////


#ifdef IS_INTEL

/**
 * Convert an array of short values between MAC and Intel endian formats.
 * @param buf Array with shorts.
 * @param len Number of short values in the array.
 */
#define SWAP_SHORTS(buf, len)        swap_shorts(buf, len)

/**
 * Convert an array of long values between MAC and Intel endian formats.
 * @param buf Array with longs.
 * @param len Number of long values in the array.
 */
#define HALF_SWAP_LONGS(buf, len)    half_swap_longs(buf, len)

/**
 * Swap upper and lower byte of all shorts in the array.
 * @param buf Array with shorts.
 * @param len Number of short values in the array.
 */
static void swap_shorts(short *buf, int len)
{
    int i;

    /* Flip bytes in each short! */
    for (i = 0; i < len; i++) {
        *buf = ((*buf & 0xFF) <<8) | ((*buf &0xFF00) >>8);
        buf++;
    }
}


/**
 * Swap upper and lower words of all longs in the array.
 * @param buf Array with longs.
 * @param len Number of long values in the array.
 */
static void half_swap_longs(Quad *buf, int len)
{
    int i;

    /* Flip half-words in each 32-bit Quad! */
    for (i = 0; i < len; i++) {
        UQuad l = (UQuad)*buf;
        *buf = (Quad)(((l & 0x0000ffffU) << 16) | ((l & 0xffff0000U) >> 16));
        buf++;
    }
}


#else


/**
 * Convert an array of short values between MAC and MAC endian formats.
 * @param buf Array with shorts.
 * @param len Number of short values in the array.
 * @note This version does not change anything since the data is already in the
 *       correct format.
 */
#define SWAP_SHORTS(buf, len)

/**
 * Convert an array of long values between MAC and MAC endian formats.
 * @param buf Array with longs.
 * @param len Number of long values in the array.
 * @note This version does not change anything since the data is already in the
 *       correct format.
 */
#define HALF_SWAP_LONGS(buf, len)


#endif

/**
 * Load an array of short values from file to memory.
 *
 * Convert to the correct processor architecture, if necessary.
 * @param buf Buffer to put the loaded short values in.
 * @param len Number of short values to load.
 * @param f   File handle of the file to load from.
 * @return Load was succesfull.
 */
static bool load_short(short *buf, int len, FILE *f)
{
    size_t result = fread(buf, sizeof(short), len, f);

    if ((int)result != len) {
         return false;
    }

    SWAP_SHORTS(buf, len);        /* to intel */

    return true;
}


/**
 * Save an array of short values from memory to file.
 *
 * Convert to the correct endianness first, if necessary.
 * @param buf Buffer containing the short values to save.
 * @param len Number of short values to save.
 * @param f   File handle of the file to save to.
 * @return Save was succesfull.
 */
static bool save_short(short *buf, int len, FILE *f)
{
    SWAP_SHORTS(buf, len);        /* to MAC */

    if ((int)fwrite(buf, sizeof(short), len, f) != len) {
        return false;
    }

    SWAP_SHORTS(buf, len);        /* back to intel */

    return true;
}

/**
 * Load a city file from a given filename and (optionally) directory.
 * @param filename Name of the file to load.
 * @param dir      If not \c NULL, name of the directory containing the file.
 * @return Load was succesfull.
 */
bool Micropolis::loadFileDir(const char *filename, const char *dir)
{
    char *path = NULL;
    FILE *f;
    Quad size;

    // If needed, construct a path to the file.
    if (dir != NULL) {
        path = (char *)malloc(strlen(dir) + 1 + strlen(filename) + 1);
        sprintf(path, "%s/%s", dir, filename);
        filename = path;
    }

    // Open the file.
    f = fopen(filename, "rb");

    // Before checking whether open() succeeded, first drop the path.
    if (path != NULL) {
        free(path);
    }

    // open() failed; report failure.
    if (f == NULL) {
        return false;
    }

    fseek(f, 0L, SEEK_END);
    size = ftell(f);
    fseek(f, 0L, SEEK_SET);

    bool result =
      (size == 27120) &&
      load_short(resHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(comHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(indHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(crimeHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(pollutionHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(moneyHist, HISTORY_LENGTH / sizeof(short), f) &&
      load_short(miscHist, MISC_HISTORY_LENGTH / sizeof(short), f) &&
      load_short(((short *)&map[0][0]), WORLD_W * WORLD_H, f);

    fclose(f);

    return result;
}

static bool read_shorts_mem(short *dst, int count, const unsigned char **cursor, const unsigned char *end)
{
    size_t bytes = (size_t)count * sizeof(short);
    if ((size_t)(end - *cursor) < bytes) {
        return false;
    }
    memcpy(dst, *cursor, bytes);
    *cursor += bytes;
    SWAP_SHORTS(dst, count);
    return true;
}

static bool write_shorts_mem(unsigned char **cursor, unsigned char *end, short *src, int count)
{
    size_t bytes = (size_t)count * sizeof(short);
    if ((size_t)(end - *cursor) < bytes) {
        return false;
    }
    SWAP_SHORTS(src, count);
    memcpy(*cursor, src, bytes);
    SWAP_SHORTS(src, count);
    *cursor += bytes;
    return true;
}

void Micropolis::initLoadedState()
{
    Micropolis *self = this;
    Quad n;

    memcpy(&n, self->miscHist + 50, sizeof(Quad));
    HALF_SWAP_LONGS(&n, 1);
    self->setFunds(n);

    memcpy(&n, self->miscHist + 8, sizeof(Quad));
    HALF_SWAP_LONGS(&n, 1);
    self->cityTime = n;

    self->setAutoBulldoze(self->miscHist[52] != 0);
    self->setAutoBudget(self->miscHist[53] != 0);
    self->setAutoGoto(self->miscHist[54] != 0);
    self->setEnableSound(self->miscHist[55] != 0);
    self->setCityTax(self->miscHist[56]);
    self->setSpeed(self->miscHist[57]);
    self->changeCensus();
    self->mustUpdateOptions = true;

    memcpy(&n, self->miscHist + 58, sizeof(Quad));
    HALF_SWAP_LONGS(&n, 1);
    self->policePercent = ((float)n) / 65536.0f;

    memcpy(&n, self->miscHist + 60, sizeof(Quad));
    HALF_SWAP_LONGS(&n, 1);
    self->firePercent = ((float)n) / 65536.0f;

    memcpy(&n, self->miscHist + 62, sizeof(Quad));
    HALF_SWAP_LONGS(&n, 1);
    self->roadPercent = ((float)n) / 65536.0f;

    if (self->policePercent < 0.0f || self->policePercent > 1.0f) self->policePercent = 1.0f;
    if (self->firePercent < 0.0f || self->firePercent > 1.0f) self->firePercent = 1.0f;
    if (self->roadPercent < 0.0f || self->roadPercent > 1.0f) self->roadPercent = 1.0f;

    self->cityTime = max((Quad)0, self->cityTime);

    if (self->cityTax > 20 || self->cityTax < 0) {
        self->setCityTax(7);
    }

    if (self->simSpeed < 0 || self->simSpeed > 3) {
        self->setSpeed(3);
    }

    self->setSpeed(self->simSpeed);
    self->setPasses(1);
    self->initFundingLevel();

    self->initWillStuff();
    self->scenario = SC_NONE;
    self->initSimLoad = 1;
    self->doInitialEval = false;
    self->doSimInit();
    self->invalidateMaps();
}

bool Micropolis::loadFromMemory(const unsigned char *data, size_t size)
{
    if (!data || size != 27120) {
        return false;
    }

    const unsigned char *cur = data;
    const unsigned char *end = data + size;

    bool result =
        read_shorts_mem(resHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(comHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(indHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(crimeHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(pollutionHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(moneyHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(miscHist, MISC_HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(((short *)&map[0][0]), WORLD_W * WORLD_H, &cur, end);

    if (!result) {
        return false;
    }

    initLoadedState();
    return true;
}

bool Micropolis::loadScenarioFromMemory(Scenario s, const unsigned char *data, size_t size)
{
    if (!data || size != 27120) {
        return false;
    }

    const char *name = "Dullsville";
    cityFileName = "";
    setGameLevel(LEVEL_EASY);

    if (s < SC_DULLSVILLE || s > SC_RIO) {
        s = SC_DULLSVILLE;
    }

    switch (s) {
        case SC_DULLSVILLE:     name = "Dullsville";     scenario = SC_DULLSVILLE;     cityTime = ((1900 - 1900) * 48) + 2; setFunds(5000);  break;
        case SC_SAN_FRANCISCO:  name = "San Francisco";  scenario = SC_SAN_FRANCISCO;  cityTime = ((1906 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_HAMBURG:        name = "Hamburg";        scenario = SC_HAMBURG;        cityTime = ((1944 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_BERN:           name = "Bern";           scenario = SC_BERN;           cityTime = ((1965 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_TOKYO:          name = "Tokyo";          scenario = SC_TOKYO;          cityTime = ((1957 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_DETROIT:        name = "Detroit";        scenario = SC_DETROIT;        cityTime = ((1972 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_BOSTON:         name = "Boston";         scenario = SC_BOSTON;         cityTime = ((2010 - 1900) * 48) + 2; setFunds(20000); break;
        case SC_RIO:            name = "Rio de Janeiro"; scenario = SC_RIO;            cityTime = ((2047 - 1900) * 48) + 2; setFunds(20000); break;
        default: break;
    }

    setCleanCityName(name);
    setSpeed(3);
    setCityTax(7);

    const unsigned char *cur = data;
    const unsigned char *end = data + size;

    bool result =
        read_shorts_mem(resHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(comHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(indHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(crimeHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(pollutionHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(moneyHist, HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(miscHist, MISC_HISTORY_LENGTH / (int)sizeof(short), &cur, end) &&
        read_shorts_mem(((short *)&map[0][0]), WORLD_W * WORLD_H, &cur, end);

    if (!result) {
        return false;
    }

    initWillStuff();
    initFundingLevel();
    updateFunds();
    invalidateMaps();
    initSimLoad = 1;
    doInitialEval = false;
    doSimInit();
    didLoadScenario();
    return true;
}

bool Micropolis::saveToMemory(unsigned char *out, size_t size)
{
    if (!out || size != 27120) {
        return false;
    }

    Quad n;
    n = totalFunds;
    HALF_SWAP_LONGS(&n, 1);
    memcpy(miscHist + 50, &n, sizeof(Quad));

    n = cityTime;
    HALF_SWAP_LONGS(&n, 1);
    memcpy(miscHist + 8, &n, sizeof(Quad));

    miscHist[52] = autoBulldoze;
    miscHist[53] = autoBudget;
    miscHist[54] = autoGoto;
    miscHist[55] = enableSound;
    miscHist[57] = simSpeed;
    miscHist[56] = cityTax;

    n = (Quad)(policePercent * 65536.0f);
    HALF_SWAP_LONGS(&n, 1);
    memcpy(miscHist + 58, &n, sizeof(Quad));

    n = (Quad)(firePercent * 65536.0f);
    HALF_SWAP_LONGS(&n, 1);
    memcpy(miscHist + 60, &n, sizeof(Quad));

    n = (Quad)(roadPercent * 65536.0f);
    HALF_SWAP_LONGS(&n, 1);
    memcpy(miscHist + 62, &n, sizeof(Quad));

    unsigned char *cur = out;
    unsigned char *end = out + size;

    return
        write_shorts_mem(&cur, end, resHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, comHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, indHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, crimeHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, pollutionHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, moneyHist, HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, miscHist, MISC_HISTORY_LENGTH / 2) &&
        write_shorts_mem(&cur, end, ((short *)&map[0][0]), WORLD_W * WORLD_H);
}

/**
 * Load a file, and initialize the game variables.
 * @param filename Name of the file to load.
 * @return Load was succesfull.
 */
bool Micropolis::loadFile(const char *filename)
{
    if (!loadFileDir(filename, NULL)) {
        return false;
    }

    initLoadedState();

    return true;
}


/**
 * Save a game to disk.
 * @param filename Name of the file to use for storing the game.
 * @return The game was saved successfully.
 */
bool Micropolis::saveFile(const char *filename)
{
    std::vector<unsigned char> buf(27120);
    if (!saveToMemory(buf.data(), buf.size())) {
        return false;
    }
    FILE *f = fopen(filename, "wb");
    if (f == NULL) {
        return false;
    }
    bool ok = (fwrite(buf.data(), 1, buf.size(), f) == buf.size());
    fclose(f);
    return ok;
}


/**
 * Load a scenario.
 * @param s Scenario to load.
 * @note \a s cannot be \c SC_NONE.
 */
void Micropolis::loadScenario(Scenario s)
{
    const char *name = NULL;
    const char *fname = NULL;

    cityFileName = "";

    setGameLevel(LEVEL_EASY);

    if (s < SC_DULLSVILLE || s > SC_RIO) {
        s = SC_DULLSVILLE;
    }

    switch (s) {
        case SC_DULLSVILLE:
            name = "Dullsville";
            fname = "snro.111";
            scenario = SC_DULLSVILLE;
            cityTime = ((1900 - 1900) * 48) + 2;
            setFunds(5000);
            break;
        case SC_SAN_FRANCISCO:
            name = "San Francisco";
            fname = "snro.222";
            scenario = SC_SAN_FRANCISCO;
            cityTime = ((1906 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_HAMBURG:
            name = "Hamburg";
            fname = "snro.333";
            scenario = SC_HAMBURG;
            cityTime = ((1944 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_BERN:
            name = "Bern";
            fname = "snro.444";
            scenario = SC_BERN;
            cityTime = ((1965 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_TOKYO:
            name = "Tokyo";
            fname = "snro.555";
            scenario = SC_TOKYO;
            cityTime = ((1957 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_DETROIT:
            name = "Detroit";
            fname = "snro.666";
            scenario = SC_DETROIT;
            cityTime = ((1972 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_BOSTON:
            name = "Boston";
            fname = "snro.777";
            scenario = SC_BOSTON;
            cityTime = ((2010 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        case SC_RIO:
            name = "Rio de Janeiro";
            fname = "snro.888";
            scenario = SC_RIO;
            cityTime = ((2047 - 1900) * 48) + 2;
            setFunds(20000);
            break;
        default:
            NOT_REACHED();
            break;
    }

    setCleanCityName(name);
    setSpeed(3);
    setCityTax(7);

    loadFileDir(
        fname,
        resourceDir.c_str());

    initWillStuff();
    initFundingLevel();
    updateFunds();
    invalidateMaps();
    initSimLoad = 1;
    doInitialEval = false;
    doSimInit();
    didLoadScenario();
}


/** Report to the front-end that the scenario was loaded. */
void Micropolis::didLoadScenario()
{
    callback("didLoadScenario", "");
}

/**
 * Try to load a new game from disk.
 * @param filename Name of the file to load.
 * @return Game was loaded successfully.
 * @todo In what state is the game left when loading fails?
 * @todo String normalization code is duplicated in Micropolis::saveCityAs().
 *       Extract to a sub-function.
 * @bug Function fails if \c lastDot<lastSlash (ie with \c "x.y/bla" )
 */
bool Micropolis::loadCity(const char *filename)
{
    if (loadFile(filename)) {

        cityFileName = filename;

        unsigned int lastSlash = cityFileName.find_last_of('/');
        unsigned int pos = (lastSlash == std::string::npos) ? 0 : lastSlash + 1;

        unsigned int lastDot = cityFileName.find_last_of('.');
        unsigned int last =
            (lastDot == std::string::npos) ? cityFileName.length() : lastDot;

        std::string newCityName = cityFileName.substr(pos, last - pos);
        setCityName(newCityName);

        didLoadCity();

        return true;

    } else {

        didntLoadCity((filename && *filename) ? filename : "(null)");

        return false;

    }
}

/** Report to the frontend that the game was successfully loaded. */
void Micropolis::didLoadCity()
{
    callback("didLoadCity", "");
}


/**
 * Report to the frontend that the game failed to load.
 * @param msg File that attempted to load
 */
void Micropolis::didntLoadCity(const char *msg)
{
    callback("didntLoadCity", "s", msg);
}


/**
 * Try to save the game.
 * @todo This is a no-op if the Micropolis::cityFileName is empty.
 *       In that case, we should probably warn the user about the failure.
 */
void Micropolis::saveCity()
{
    if (cityFileName.length() == 0) {

        doSaveCityAs();

    } else {
        if (saveFile(cityFileName.c_str())) {

            didSaveCity();

        } else {

            didntSaveCity(cityFileName.c_str());

        }
    }
}


/** Report to the frontend that the city is being saved. */
void Micropolis::doSaveCityAs()
{
    callback("saveCityAs", "");
}


/** Report to the frontend that the city was saved successfully. */
void Micropolis::didSaveCity()
{
    callback("didSaveCity", "");
}


/**
 * Report to the frontend that the city could not be saved.
 * @param msg Name of the file used
 */
void Micropolis::didntSaveCity(const char *msg)
{
    callback("didntSaveCity", "s", msg);
}


/**
 * Save the city under a new name (?)
 * @param filename Name of the file to use for storing the game.
 * @todo String normalization code is duplicated in Micropolis::loadCity().
 *       Extract to a sub-function.
 * @bug Function fails if \c lastDot<lastSlash (ie with \c "x.y/bla" )
 */
void Micropolis::saveCityAs(const char *filename)
{
    cityFileName = filename;

    if (saveFile(cityFileName.c_str())) {

        unsigned int lastDot = cityFileName.find_last_of('.');
        unsigned int lastSlash = cityFileName.find_last_of('/');

        unsigned int pos =
            (lastSlash == std::string::npos) ? 0 : lastSlash + 1;
        unsigned int last =
            (lastDot == std::string::npos) ? cityFileName.length() : lastDot;
        unsigned int len =
            last - pos;
        std::string newCityName =
            cityFileName.substr(pos, len);

        setCityName(newCityName);

        didSaveCity();

    } else {

        didntSaveCity(cityFileName.c_str());

    }
}


////////////////////////////////////////////////////////////////////////
