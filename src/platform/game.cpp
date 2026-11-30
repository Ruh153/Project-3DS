/*
    Copyright 2022-2024 Hydr8gon
    Copyright 2026 Project 3DS contributors
    Modified 2026 by Project 3DS contributors.

    This file is part of Project 3DS, a derivative work of Project DS
    <https://github.com/Hydr8gon/Project-DS>.

    SPDX-License-Identifier: GPL-3.0-or-later
    This file is licensed under the GNU General Public License, version 3 or
    later. It is distributed in the hope that it will be useful, but WITHOUT
    ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
    FITNESS FOR A PARTICULAR PURPOSE. See LICENSE for the full licence text.
*/

#include "game.h"

#include <3ds.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <vector>

#include "core/clock.h"
#include "platform.h"
#include "theme.h"

namespace p3ds {

/** The colours the difficulty tabs are shown in, as citro2d packs them. */
static const uint32_t *const DifficultyColours = theme::Difficulty;

/** The size of the gameplay field on the top screen. */
static const int FieldWidth = 400;
static const int FieldHeight = 240;

/** The bottom screen. */
static const int ScreenWidth = 320;
static const int ScreenHeight = 240;

/** How many songs are shown at once. */
static const int VisibleSongs = 7;

Game::Game(Config &config, SongDatabase &database, GameEngine &engine, AudioEngine &audio,
           RenderContext &render, InputMapper &mapper)
    : config(config), database(database), engine(engine), audio(audio), render(render),
      mapper(mapper), clock(platform::TICK_RATE)
{
}

void Game::init()
{
    // Scan the chart files and build the song list of every difficulty
    DIR *dir = opendir(config.dataPath("dsc").c_str());

    if (dir)
    {
        while (dirent *entry = readdir(dir))
            database.addChartFileName(entry->d_name);

        closedir(dir);
    }

    database.sortCharts(sortAlphabetical);
}

void Game::run()
{
    while (running && aptMainLoop())
        songList();
}

void Game::songList()
{
    // Make sure there is something to play at all. An empty difficulty is
    // handled by the list itself, so the player can switch to another tab.
    bool hasCharts = false;

    for (int i = 0; i < DifficultyCount; i++)
    {
        if (!database.charts(i).empty())
        {
            hasCharts = true;
            break;
        }
    }

    if (!hasCharts)
    {
        render.beginFrame();
        render.beginBottom();
        render.clearBottom(InterfaceBackgroundColour);
        render.drawBackdrop(false);
        render.drawPanel(8, 64, 304, 84, theme::PanelDeep, theme::Alert);
        render.drawText(20, 72, "// NO DATA", theme::Alert);
        render.drawText(20, 94, "No chart files were found.", theme::Ice);
        render.drawText(20, 112, "Place the .dsc files in", theme::Dim);
        render.drawText(20, 128, config.dataPath("dsc") + ".", theme::Cyan);
        render.endBottom();
        render.endFrame();

        while (running && aptMainLoop())
        {
            hidScanInput();

            // Start Key exits
            if (hidKeysDown() & KEY_START)
            {
                running = false;
                break;
            }
        }

        return;
    }

    // Keep the selection inside the current list; an empty tab has none
    const std::vector<std::string> &initialCharts = database.charts(difficulty);

    if (initialCharts.empty() || selection < 0)
        selection = 0;
    else if (selection >= (int)initialCharts.size())
        selection = (int)initialCharts.size() - 1;

    uint32_t frames = 0;
    bool preview = true;

    while (running && aptMainLoop())
    {
        hidScanInput();

        uint32_t down = hidKeysDown();
        uint32_t held = hidKeysHeld();
        bool scrolling = (held & (KEY_DUP | KEY_DDOWN)) != 0;

        const std::vector<std::string> &charts = database.charts(difficulty);

        render.beginFrame();
        drawSongList();
        render.endFrame();

        if (!scrolling)
            frames = 0;

        // The song that is selected is played as a preview
        if (preview && !scrolling && !charts.empty())
        {
            preview = false;
            audio.play(config.songPath(charts[selection]), 0);
        }

        if ((down & KEY_A) && !charts.empty())
        {
            // The song is played, and the list is left
            std::string id = charts[selection];
            int songDifficulty = difficulty;

            audio.stop();

            PlayResult result = playSong(id, songDifficulty);

            if (result != PlayResult::Ok)
                showPlayError(result, id, songDifficulty);

            return;
        }
        else if (down & KEY_Y)
        {
            // The way the songs are sorted is changed
            sortAlphabetical = !sortAlphabetical;
            database.sortCharts(sortAlphabetical);
            selection = 0;
            audio.stop();
            preview = true;
        }
        else if (down & KEY_DLEFT)
        {
            // The difficulty tab is moved to the left
            changeDifficulty(-1);
            audio.stop();
            preview = true;
        }
        else if (down & KEY_DRIGHT)
        {
            // The difficulty tab is moved to the right
            changeDifficulty(1);
            audio.stop();
            preview = true;
        }
        else if ((held & KEY_DUP) && !charts.empty())
        {
            // The selection is moved up, with wraparound
            if (frames > 30 || frames++ == 0)
            {
                if (--selection < 0)
                    selection = charts.size() - 1;

                audio.stop();
                preview = true;
            }
        }
        else if ((held & KEY_DDOWN) && !charts.empty())
        {
            // The selection is moved down, with wraparound
            if (frames > 30 || frames++ == 0)
            {
                if (++selection >= (int)charts.size())
                    selection = 0;

                audio.stop();
                preview = true;
            }
        }

        if (down & KEY_START)
        {
            running = false;
            break;
        }
    }
}

void Game::changeDifficulty(int delta)
{
    const std::vector<std::string> &current = database.charts(difficulty);
    std::string selectedId;
    int oldSelection = selection;

    if (selection >= 0 && selection < (int)current.size())
        selectedId = current[selection];

    if (oldSelection < 0)
        oldSelection = 0;

    int nextDifficulty = (difficulty + delta + DifficultyCount) % DifficultyCount;
    const std::vector<std::string> &next = database.charts(nextDifficulty);

    difficulty = nextDifficulty;

    // An empty tab has no selection to keep; the list shows its own message
    if (next.empty())
    {
        selection = 0;
        return;
    }

    std::vector<std::string>::const_iterator found = std::find(next.begin(), next.end(), selectedId);

    if (!selectedId.empty() && found != next.end())
        selection = (int)(found - next.begin());
    else
        selection = std::max(0, std::min(oldSelection, (int)next.size() - 1));
}

PlayResult Game::loadChart(const std::string &id, int songDifficulty)
{
    // The chart is loaded from the file
    std::string path = config.chartPath(id, songDifficulty);
    FILE *file = fopen(path.c_str(), "rb");

    if (!file)
        return PlayResult::ChartMissing;

    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        return PlayResult::ChartUnreadable;
    }

    long size = ftell(file);

    if (size <= 0 || fseek(file, 0, SEEK_SET) != 0)
    {
        fclose(file);
        return PlayResult::ChartUnreadable;
    }

    std::vector<uint8_t> data((size_t)size);
    size_t read = fread(&data[0], 1, data.size(), file);
    fclose(file);

    if (read != data.size())
        return PlayResult::ChartUnreadable;

    Chart chart = ChartLoader::parse(&data[0], data.size());

    // A chart that was cut off or has no end opcode would never finish
    if (!chart.valid || !chart.ended)
        return PlayResult::ChartUnreadable;

    engine.setChart(chart);
    engine.setField(FieldConfig());
    engine.setDifficulty(songDifficulty);
    return PlayResult::Ok;
}

PlayResult Game::playSong(const std::string &id, int songDifficulty)
{
    currentId = id;
    currentDifficulty = songDifficulty;

    // The chart is loaded once. A retry repeats the same chart, because the
    // file cannot change while the song is being played.
    PlayResult loaded = loadChart(id, songDifficulty);

    if (loaded != PlayResult::Ok)
        return loaded;

    // A retry goes around this loop instead of calling playSong again, so the
    // stack does not grow with every attempt. The engine is reset and the
    // music is prepared again, because the lag config may have changed.
    while (running)
    {
        engine.reset();

        // The first buffers of the song are decoded before the chart clock
        // starts, so the music can start on the exact frame the chart says
        if (!audio.prepare(config.songPath(id), lagConfigMs))
            return PlayResult::AudioUnavailable;

        if (gameLoop() != FlowResult::Retry)
            break;
    }

    return PlayResult::Ok;
}

void Game::showPlayError(PlayResult result, const std::string &id, int songDifficulty)
{
    std::string message;
    std::string path;

    switch (result)
    {
        case PlayResult::ChartMissing:
            message = "The chart file is missing:";
            path = config.chartPath(id, songDifficulty);
            break;

        case PlayResult::ChartUnreadable:
            message = "The chart file cannot be read:";
            path = config.chartPath(id, songDifficulty);
            break;

        case PlayResult::AudioUnavailable:
            message = "The music file is missing or cannot be decoded:";
            path = config.songPath(id);
            break;

        default:
            return;
    }

    while (running && aptMainLoop())
    {
        hidScanInput();

        render.beginFrame();
        render.beginBottom();
        render.clearBottom(InterfaceBackgroundColour);
        render.drawBackdrop(false);
        render.drawPanel(8, 66, 304, 124, theme::PanelDeep, theme::Cyan);
        render.drawText(20, 76, "// SYSTEM", theme::Cyan);
        render.drawText(20, 96, message, theme::Ice);

        // The path can be longer than the line, so it is split over two lines
        if (path.size() > 38)
        {
            render.drawText(20, 116, path.substr(0, 38), theme::Dim);
            render.drawText(20, 132, path.substr(38), theme::Dim);
        }
        else
        {
            render.drawText(20, 116, path, theme::Dim);
        }

        render.drawText(20, 164, "[A]  Return to the song list", theme::Magenta);
        render.endBottom();
        render.endFrame();

        if (hidKeysDown() & KEY_A)
            break;

        if (hidKeysDown() & KEY_START)
        {
            running = false;
            break;
        }
    }
}

FlowResult Game::gameLoop()
{
    // The gameplay time starts when the song starts
    clock.reset(platform::ticks());
    suspended = false;

    uint32_t now = 0;
    uint32_t lastNow = 0;
    bool musicStarted = false;

    while (running && aptMainLoop())
    {
        hidScanInput();

        now += clock.advance(platform::ticks());
        uint32_t delta = now - lastNow;
        lastNow = now;

        engine.beginFrame(now, delta);

        uint32_t down = mapper.map(platform::pressedButtons());
        uint32_t held = mapper.map(platform::heldButtons());
        uint32_t up = mapper.map(platform::releasedButtons());

        engine.handleInput(down, held, up);

        // The music starts when the chart says so, which is the moment the
        // chart starts as well
        if (engine.hasMusicStarted() && !musicStarted)
        {
            musicStarted = true;
            audio.start();
        }

        render.beginFrame();
        drawGame();
        render.endFrame();

        if (platform::pressedButtons() & KEY_START)
        {
            FlowResult result = pauseMenu(true);

            if (result == FlowResult::Resume)
            {
                // The game stays where it was, and the music goes on where it
                // was paused
                clock.reset(platform::ticks());
                continue;
            }

            return result;
        }

        if (engine.currentLife() == 0 || (engine.isFinished() && engine.activeNotes().empty()))
        {
            bool fail = engine.currentLife() == 0;
            audio.stop();
            return resultsScreen(fail);
        }
    }

    return FlowResult::SongList;
}

FlowResult Game::pauseMenu(bool pause)
{
    // The music is paused while the game is paused, and stopped when the
    // results are shown
    if (pause)
        audio.pause();
    else
        audio.stop();

    // The game cannot be resumed once the lag config was changed, because
    // the music would be out of sync with the chart
    bool canResume = pause;

    pauseItem = pause ? 0 : 1;
    uint32_t frames = 0;

    while (running && aptMainLoop())
    {
        hidScanInput();

        uint32_t down = hidKeysDown();
        uint32_t held = hidKeysHeld();
        bool navigating = (held & (KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT)) != 0;

        // The frame is started before a screen is selected: the commands of a
        // scene that is selected outside of a frame are discarded
        render.beginFrame();
        render.beginBottom();
        render.clearBottom(InterfaceBackgroundColour);
        render.drawBackdrop(false);
        drawPauseMenu(canResume);
        render.endBottom();
        render.endFrame();

        if (!navigating)
            frames = 0;

        if (down & KEY_A)
        {
            switch (pauseItem)
            {
                case 0: // Resume the game
                    audio.resume();
                    return FlowResult::Resume;

                case 2: // The lag config
                    continue;

                case 3: // Back to the song list
                    audio.stop();
                    return FlowResult::SongList;

                case 1: // Try again
                {
                    audio.stop();
                    return FlowResult::Retry;
                }
            }
        }
        else if (held & KEY_DUP)
        {
            if (frames > 30 || frames++ == 0)
            {
                int lowest = canResume ? 0 : 1;

                if (--pauseItem < lowest)
                    pauseItem = 3;
            }
        }
        else if (held & KEY_DDOWN)
        {
            if (frames > 30 || frames++ == 0)
            {
                if (++pauseItem > 3)
                    pauseItem = canResume ? 0 : 1;
            }
        }
        else if (pauseItem == 2 && (held & KEY_DLEFT))
        {
            // The lag config is made smaller
            if ((frames > 30 || frames++ == 0) && lagConfigMs > -1000)
            {
                lagConfigMs--;
                canResume = false;
            }
        }
        else if (pauseItem == 2 && (held & KEY_DRIGHT))
        {
            // The lag config is made bigger
            if ((frames > 30 || frames++ == 0) && lagConfigMs < 1000)
            {
                lagConfigMs++;
                canResume = false;
            }
        }
    }

    return FlowResult::SongList;
}

FlowResult Game::resultsScreen(bool fail)
{
    const Results &results = engine.getResults();
    SongData &data = database.song(atoi(currentId.c_str()));

    uint8_t rank = SongDatabase::calculateRank(results, currentDifficulty, fail);

    // The results are saved if they are better than the ones that are saved
    bool update = false;

    if (engine.score() > data.scores[currentDifficulty])
        update = true, data.scores[currentDifficulty] = engine.score();

    if (results.clear > data.clears[currentDifficulty])
        update = true, data.clears[currentDifficulty] = results.clear;

    if (rank > data.ranks[currentDifficulty])
        update = true, data.ranks[currentDifficulty] = rank;

    if (update)
    {
        FILE *file = fopen(config.scoresPath().c_str(), "w");

        if (file)
        {
            std::string text = database.serializeScores();
            fwrite(text.c_str(), 1, text.size(), file);
            fclose(file);
        }
    }

    while (running && aptMainLoop())
    {
        hidScanInput();

        // The frame is started before a screen is selected, the same way as
        // the pause menu, or nothing is drawn
        render.beginFrame();
        render.beginBottom();
        render.clearBottom(InterfaceBackgroundColour);
        render.drawBackdrop(false);
        drawResults();
        render.endBottom();
        render.endFrame();

        if (hidKeysDown() & KEY_A)
            break;
    }

    return pauseMenu(false);
}

void Game::onSuspend()
{
    // The game and the music are paused while the HOME menu is open or the
    // console sleeps. The music only starts again afterwards if it was not
    // already paused by the pause menu. The two suspend paths can overlap, so
    // a second one must not overwrite the state of the first.
    if (!suspended)
    {
        suspended = true;
        resumeMusicAfterSuspend = audio.isPlaying() && !audio.isPaused();
    }

    audio.pause();
}

void Game::onResume()
{
    suspended = false;

    // The gameplay time does not move while the game is paused
    clock.reset(platform::ticks());

    if (resumeMusicAfterSuspend)
        audio.resume();

    resumeMusicAfterSuspend = false;
}

/** Upper-cases a short label. */
static std::string upper(const char *text)
{
    std::string out(text);

    for (size_t i = 0; i < out.size(); i++)
    {
        if (out[i] >= 'a' && out[i] <= 'z')
            out[i] = (char)(out[i] - 'a' + 'A');
    }

    return out;
}

/** Darkens a colour, keeping its opacity. */
static uint32_t darken(uint32_t colour)
{
    uint32_t out = colour & 0xFF000000;

    for (int shift = 0; shift < 24; shift += 8)
        out |= ((((colour >> shift) & 0xFF) * 6) / 10) << shift;

    return out;
}

void Game::drawTopHud()
{
    const Results &results = engine.getResults();
    SongData &data = database.song(atoi(currentId.c_str()));
    uint32_t accent = DifficultyColours[currentDifficulty];
    const float W = FieldWidth;
    const float depth = 0.7f;

    // The difficulty tag, with the LIFE tag under it
    render.fillSlant(4, 3, 66, 14, 6, accent, darken(accent), depth);
    render.strokeSlant(4, 3, 66, 14, 6, theme::White, 1.0f, depth + 0.01f);
    render.drawTextShadow(14, 5, upper(SongDatabase::difficultyName(currentDifficulty)), theme::White,
                          theme::Shadow, 0.38f);

    render.fillSlant(4, 19, 36, 10, 4, theme::rgba(0x10, 0x30, 0x20, 230), theme::rgba(0x20, 0x50, 0x30, 230),
                     depth);
    render.drawText(11, 20, "LIFE", theme::LifeTop, 0.3f);

    // The song title, behind a small hexagon
    render.fillHexagon(82, 10, 7, theme::Pink, darken(theme::Pink), depth);
    render.strokeHexagon(82, 10, 7, theme::White, 1.0f, depth + 0.01f);
    render.drawTextShadow(94, 3, data.name.substr(0, 40), theme::White, theme::rgba(0, 0, 0, 200), 0.46f);

    // The life gauge: a dark slanted tray, filled with green, with tick marks
    const float lifeLeft = 44, lifeRight = W - 104, lifeTop = 20, lifeHeight = 9;
    float lifeWidth = lifeRight - lifeLeft;
    render.fillSlant(lifeLeft, lifeTop, lifeWidth, lifeHeight, 5, theme::rgba(0, 8, 16, 220),
                     theme::rgba(0, 20, 30, 220), depth);

    if (engine.currentLife() > 0)
    {
        float amount = (float)engine.currentLife() / 255.0f;
        bool low = engine.currentLife() < 64;
        uint32_t top = low ? theme::Pink : theme::LifeTop;
        uint32_t bottom = low ? theme::Alert : theme::LifeBottom;

        // The fill keeps the slant of the tray on its left end and is cut straight on its right end
        float fill = (lifeWidth - 5) * amount;
        render.fillSlant(lifeLeft + 1, lifeTop + 1, fill + 4, lifeHeight - 2, 4, top, bottom, depth + 0.01f);
    }

    for (int i = 1; i < 10; i++)
        render.fillRect(lifeLeft + lifeWidth * i / 10.0f, lifeTop + 1, 1, lifeHeight - 2,
                        theme::rgba(0, 0, 0, 70), depth + 0.02f);

    render.strokeSlant(lifeLeft, lifeTop, lifeWidth, lifeHeight, 5, theme::rgba(0xFF, 0xFF, 0xFF, 190), 1.0f,
                       depth + 0.03f);

    // The score, with a ring in front of it
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%07lu", (unsigned long)engine.score());
    const float scoreScale = 0.7f;
    float scoreWidth = render.textWidth(buffer, scoreScale);
    render.fillCircle(W - 14 - scoreWidth - 16, 14, 8, theme::Pink, depth);
    render.fillCircle(W - 14 - scoreWidth - 16, 14, 4, theme::rgba(0x20, 0x08, 0x20, 255), depth + 0.01f);
    render.drawTextShadow(W - 8 - scoreWidth, 3, buffer, theme::White, theme::rgba(0, 0, 0, 220), scoreScale);

    // The lyrics, on a translucent strip above the clear gauge
    if (engine.hasLyricLine())
    {
        const std::vector<std::string> &lyrics = data.lyrics;

        if (engine.currentLyric() < lyrics.size())
        {
            const std::string &lyric = lyrics[engine.currentLyric()];
            bool wrap = lyric.length() > 56;
            float stripHeight = wrap ? 26.0f : 14.0f;
            float stripTop = 205.0f - stripHeight;

            render.fillSlant(4, stripTop, W - 8, stripHeight, 6, theme::rgba(0, 10, 20, 150),
                             theme::rgba(0, 10, 20, 190), depth);
            render.drawText(10, stripTop + 3, "LYRICS", theme::Teal, 0.28f);

            if (wrap)
            {
                size_t split = lyric.substr(0, 56).find_last_of(" ");
                if (split == std::string::npos)
                    split = 56;

                render.drawTextShadow(54, stripTop + 2, lyric.substr(0, split), theme::White, theme::rgba(0, 0, 0, 220));
                render.drawTextShadow(54, stripTop + 14, lyric.substr(split + 1), theme::White, theme::rgba(0, 0, 0, 220));
            }
            else
            {
                render.drawTextShadow(54, stripTop + 3, lyric, theme::White, theme::rgba(0, 0, 0, 220));
            }
        }
    }

    // The clear gauge along the bottom edge: filled up to the clear percentage, with the border
    // marked and the "stage clear" zone lit beyond it
    const float gaugeLeft = 4, gaugeWidth = W - 8, gaugeTop = 226, gaugeHeight = 10;
    float border = (float)SongDatabase::rankThreshold(currentDifficulty, 0);
    float borderX = gaugeLeft + gaugeWidth * border / 100.0f;
    float clear = results.clear < 0 ? 0 : (results.clear > 100 ? 100 : results.clear);

    render.fillRect(gaugeLeft, gaugeTop, gaugeWidth, gaugeHeight, theme::rgba(0, 8, 16, 220), depth);
    render.fillRect(borderX, gaugeTop, gaugeLeft + gaugeWidth - borderX, gaugeHeight,
                    theme::rgba(0x2E, 0xC8, 0x4A, 90), depth + 0.01f);

    float clearX = gaugeWidth * clear / 100.0f;
    if (clearX > 0)
        render.fillGradientH(gaugeLeft, gaugeTop + 1, clearX, gaugeHeight - 2, theme::Teal,
                             clear >= border ? theme::LifeTop : theme::Cyan, depth + 0.02f);

    render.strokeRect(gaugeLeft, gaugeTop, gaugeWidth, gaugeHeight, theme::rgba(0xFF, 0xFF, 0xFF, 200),
                      depth + 0.03f);
    render.drawText(borderX + 6, gaugeTop + 1, "STAGE CLEAR", theme::rgba(0xD8, 0xFF, 0xD0), 0.3f);

    // The border marker: a small triangle that points at the gauge
    C2D_DrawTriangle(borderX - 4, gaugeTop - 6, theme::White, borderX + 4, gaugeTop - 6, theme::White, borderX,
                     gaugeTop, theme::White, depth + 0.03f);
    render.drawText(borderX - 12, gaugeTop - 16, "BORDER", theme::rgba(0xFF, 0xFF, 0xFF, 200), 0.26f);

    snprintf(buffer, sizeof(buffer), "%.2f%%", (double)results.clear);
    render.drawTextShadow(8, gaugeTop - 15, buffer, theme::White, theme::rgba(0, 0, 0, 220), 0.5f);
}

void Game::drawPlayInfo()
{
    const Results &results = engine.getResults();
    SongData &data = database.song(atoi(currentId.c_str()));
    uint32_t accent = DifficultyColours[currentDifficulty];

    // The tab at the top and the title of the song
    render.fillSlant(0, 0, 130, 20, 8, theme::rgba(0x12, 0x28, 0x3A), theme::rgba(0x0A, 0x18, 0x24), 0.3f);
    render.fillRect(0, 20, 138, 2, theme::Teal, 0.31f);
    render.drawTextShadow(12, 5, "NOW PLAYING", theme::White, theme::rgba(0, 0, 0, 200), 0.42f);

    render.fillHexBar(8, 30, 304, 36, 14, theme::BarSelTop, theme::BarSelBottom, 0.3f);
    render.strokeHexBar(8, 30, 304, 36, 14, theme::White, 2.0f, 0.32f);
    render.fillHexagon(30, 48, 14, accent, darken(accent), 0.33f);
    render.strokeHexagon(30, 48, 14, theme::White, 2.0f, 0.34f);

    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%.1f", (float)((data.difficulties[currentDifficulty] & 0x1F)) / 2.0f);
    render.drawTextShadow(30 - render.textWidth(buffer, 0.42f) / 2.0f, 41, buffer, theme::White, theme::Shadow,
                          0.42f);
    render.drawTextShadow(52, 38, data.name.substr(0, 30), theme::White, theme::Shadow, 0.55f);
    render.drawTextShadow(52, 54, upper(SongDatabase::difficultyName(currentDifficulty)), theme::White,
                          theme::Shadow, 0.34f);

    // The judgements so far
    render.drawPanel(40, 78, 240, 148, theme::PanelDeep, theme::Teal);

    static const Texture judgements[5] = { TextureCool, TextureFine, TextureSafe, TextureSad, TextureMiss };
    uint32_t counts[5] = { results.cools, results.fines, results.safes, results.sads, results.misses };

    for (int i = 0; i < 5; i++)
    {
        float y = 88 + 18.0f * i;
        render.drawTexture(judgements[i], 56, y);

        snprintf(buffer, sizeof(buffer), "%lu", (unsigned long)counts[i]);
        render.drawText(264 - render.textWidth(buffer, 0.5f), y - 1, buffer, theme::White, 0.5f);
    }

    render.fillRect(52, 182, 216, 1, theme::withAlpha(theme::Teal, 140), 0.33f);
    render.drawText(56, 192, "MAX COMBO", theme::Teal, 0.4f);

    snprintf(buffer, sizeof(buffer), "%lu", (unsigned long)results.comboMax);
    render.drawText(264 - render.textWidth(buffer, 0.55f), 190, buffer, theme::Gold, 0.55f);
}

void Game::drawGame()
{
    // The top screen holds the gameplay
    render.beginTop();
    render.clearTop(BackgroundColour);
    render.drawBackdrop(true);

    const std::deque<Note> &notes = engine.activeNotes();

    // The holes of the notes are drawn at a depth behind the notes, so an
    // approaching note covers its hole instead of the other way round
    for (size_t i = 0; i < notes.size(); i++)
    {
        const Note &note = notes[i];
        bool multi = GameEngine::isMultiNote(notes, i);

        if (note.type & NOTE_SLIDE_CONT)
        {
            Texture hole = (note.type & 0xF) == 4 ? TextureSliderLeftHeldHole : TextureSliderRightHeldHole;
            if (multi)
                hole = (note.type & 0xF) == 4 ? TextureMultiSliderLeftHeldHole : TextureMultiSliderRightHeldHole;

            render.drawTexture(hole, note.x, note.y, 0.0f, 0.2f);
        }
        else
        {
            Texture hole = TextureTriangleHole;
            Texture multiHole = TextureMultiTriangleHole;

            switch (note.type & 0xF)
            {
                case 0: hole = TextureTriangleHole; multiHole = TextureMultiTriangleHole; break;
                case 1: hole = TextureCircleHole; multiHole = TextureMultiCircleHole; break;
                case 2: hole = TextureCrossHole; multiHole = TextureMultiCrossHole; break;
                case 3: hole = TextureSquareHole; multiHole = TextureMultiSquareHole; break;
                case 4: hole = TextureSliderLeftHole; multiHole = TextureMultiSliderLeftHole; break;
                case 5: hole = TextureSliderRightHole; multiHole = TextureMultiSliderRightHole; break;
                default: break;
            }

            render.drawTexture(multi ? multiHole : hole, note.x, note.y, 0.0f, 0.2f);

            // The timing arrow shows how much time is left until the note
            // has to be hit
            render.drawTextureCentered(TextureArrow, note.x + 16, note.y + 16,
                                       (float)note.arrow * 6.2831853f / 65536.0f, 0.4f);

            // A held note is shown with a bar
            if (note.type & NOTE_HELD)
                render.drawTexture(TextureHold, note.x, note.y + 20, 0.0f, 0.45f);
        }
    }

    // The notes themselves
    for (size_t i = 0; i < notes.size(); i++)
    {
        const Note &note = notes[i];
        bool multi = GameEngine::isMultiNote(notes, i);

        Texture image = TextureTriangle;

        if (note.type & NOTE_SLIDE_CONT)
            image = (note.type & 0xF) == 4 ? TextureSliderLeftHeld : TextureSliderRightHeld;
        else
        {
            switch (note.type & 0xF)
            {
                case 0: image = TextureTriangle; break;
                case 1: image = TextureCircle; break;
                case 2: image = TextureCross; break;
                case 3: image = TextureSquare; break;
                case 4: image = TextureSliderLeft; break;
                case 5: image = TextureSliderRight; break;
                default: break;
            }
        }

        if (multi)
        {
            switch (image)
            {
                case TextureTriangle: image = TextureMultiTriangle; break;
                case TextureCircle: image = TextureMultiCircle; break;
                case TextureCross: image = TextureMultiCross; break;
                case TextureSquare: image = TextureMultiSquare; break;
                case TextureSliderLeft: image = TextureMultiSliderLeft; break;
                case TextureSliderRight: image = TextureMultiSliderRight; break;
                case TextureSliderLeftHeld: image = TextureMultiSliderLeftHeld; break;
                case TextureSliderRightHeld: image = TextureMultiSliderRightHeld; break;
                default: break;
            }
        }

        int x = note.x + (note.ofsX >> 8);
        int y = note.y + (note.ofsY >> 8);

        if (x > -32 && x < FieldWidth && y > -32 && y < FieldHeight)
            render.drawTexture(image, x, y, 0.0f, 0.55f);
    }

    // The judgement of the last note is shown next to it
    if (engine.judgementTimer() > 0)
    {
        Texture judgement = TextureCool;

        switch (engine.judgementType())
        {
            case JudgementFine: judgement = TextureFine; break;
            case JudgementSafe: judgement = TextureSafe; break;
            case JudgementSad: judgement = TextureSad; break;
            case JudgementMiss: judgement = TextureMiss; break;
            default: judgement = TextureCool; break;
        }

        uint32_t combo = engine.currentCombo();
        int32_t x = 32;
        float popupX = engine.judgementX() + x - 32;

        if (combo > 1)
        {
            int digits = 0;
            for (uint32_t c = combo; c > 0; c /= 10)
                digits++;

            // Place the popup to the left of the combo digits. The 7-pixel
            // advance centres it on the digits; the rendered width is measured
            // below to right-align the text.
            x += 7 * digits / 2;

            char buffer[16];
            snprintf(buffer, sizeof(buffer), "%lu", (unsigned long)combo);

            // A glyph sits a few pixels down in the font's line box, so raise
            // the text to keep the top of the digits level with the popup
            float comboLeft = engine.judgementX() + x + 1 - render.textWidth(buffer);
            render.drawText(comboLeft, engine.judgementY() - 3.0f, buffer, theme::Ice, 0.4f, 0.65f);
            popupX = comboLeft - 32;
        }

        render.drawTexture(judgement, popupX, engine.judgementY(), 0.0f, 0.6f);
    }

    drawTopHud();
    render.endTop();

    // The bottom screen shows the song and how the play is going
    render.beginBottom();
    render.clearBottom(InterfaceBackgroundColour);
    render.drawBackdrop(false);
    drawPlayInfo();
    render.endBottom();
}

void Game::drawSongList()
{
    const std::vector<std::string> &charts = database.charts(difficulty);

    render.beginBottom();
    render.clearBottom(InterfaceBackgroundColour);
    render.drawBackdrop(false);

    uint32_t accent = DifficultyColours[difficulty];

    // The title tab in the corner
    render.fillSlant(0, 0, 134, 20, 8, theme::rgba(0x12, 0x28, 0x3A), theme::rgba(0x0A, 0x18, 0x24), 0.3f);
    render.fillRect(0, 20, 142, 2, theme::Teal, 0.31f);
    render.drawTextShadow(12, 5, "RHYTHM GAME", theme::White, theme::rgba(0, 0, 0, 200), 0.42f);
    render.drawText(ScreenWidth - 8 - render.textWidth("PROJECT 3DS", 0.38f), 6, "PROJECT 3DS", theme::Navy, 0.38f);

    // The difficulty tabs: slanted pills, with the current one lit
    static const char *tabNames[5] = { "EASY", "NORMAL", "HARD", "EXTREME", "EX-EX" };

    for (int i = 0; i < 5; i++)
    {
        float x = 4 + 62.0f * i;
        bool current = (i == difficulty);
        uint32_t tint = DifficultyColours[i];

        if (current)
        {
            render.fillSlant(x, 25, 60, 16, 6, tint, darken(tint), 0.3f);
            render.strokeSlant(x, 25, 60, 16, 6, theme::White, 2.0f, 0.32f);
        }
        else
        {
            render.fillSlant(x, 25, 60, 16, 6, theme::rgba(0xFF, 0xFF, 0xFF, 150), theme::rgba(0xD0, 0xE4, 0xEE, 150), 0.3f);
            render.strokeSlant(x, 25, 60, 16, 6, theme::rgba(0x60, 0x78, 0x88, 160), 1.0f, 0.31f);
        }

        float scale = 0.36f;
        render.drawTextShadow(x + 33 - render.textWidth(tabNames[i], scale) / 2.0f, 29, tabNames[i],
                              current ? theme::White : theme::rgba(0x50, 0x68, 0x78),
                              current ? theme::Shadow : theme::rgba(0xFF, 0xFF, 0xFF, 120), scale);
    }

    if (charts.empty())
    {
        render.drawTextCentered(ScreenWidth / 2, 120, "NO SONGS IN THIS DIFFICULTY", theme::Navy);
    }

    // The list is a wheel: the selected song sits in a fixed slot, and the
    // songs around it step away to the right
    const int above = 2, below = 3;
    const float rowHeight = 22, rowGap = 3, selectedHeight = 38, listTop = 48;

    for (int d = -above; d <= below && !charts.empty(); d++)
    {
        int index = selection + d;

        if (index < 0 || index >= (int)charts.size())
            continue;

        SongData &data = database.song(atoi(charts[index].c_str()));
        bool selected = (d == 0);
        int distance = d < 0 ? -d : d;

        float y = d < 0 ? listTop + (above + d) * (rowHeight + rowGap)
                        : (d == 0 ? listTop + above * (rowHeight + rowGap)
                                  : listTop + above * (rowHeight + rowGap) + selectedHeight + rowGap
                                        + (d - 1) * (rowHeight + rowGap));
        float h = selected ? selectedHeight : rowHeight;
        float x = 6 + 12.0f * distance;
        float w = 312 - x;
        char buffer[64];

        snprintf(buffer, sizeof(buffer), "%.1f", (float)((data.difficulties[difficulty] & 0x1F)) / 2.0f);

        if (selected)
        {
            // A soft shadow, the bar, and the badge that carries the level
            render.fillHexBar(x + 2, y + 3, w, h, 16, theme::rgba(0, 0, 0, 40), theme::rgba(0, 0, 0, 60), 0.29f);
            render.fillHexBar(x, y, w, h, 16, theme::BarSelTop, theme::BarSelBottom, 0.3f);
            render.strokeHexBar(x, y, w, h, 16, theme::White, 2.0f, 0.32f);

            float cy = y + h / 2.0f;
            render.fillHexagon(x + 17, cy, 15, accent, darken(accent), 0.33f);
            render.strokeHexagon(x + 17, cy, 15, theme::White, 2.0f, 0.34f);
            render.drawTextShadow(x + 17 - render.textWidth(buffer, 0.42f) / 2.0f, cy - 6, buffer,
                                  theme::White, theme::Shadow, 0.42f);

            render.drawTextShadow(x + 40, y + 5, data.name.substr(0, 28), theme::White, theme::Shadow, 0.52f);

            char line[96];
            snprintf(line, sizeof(line), "%07lu     %.2f%%     %s", (unsigned long)data.scores[difficulty],
                     (double)data.clears[difficulty], SongDatabase::rankName(data.ranks[difficulty]));
            render.drawTextShadow(x + 40, y + 22, line, theme::White, theme::Shadow, 0.34f);
        }
        else
        {
            render.fillHexBar(x, y, w, h, 11, theme::BarTop, theme::BarBottom, 0.3f);
            render.strokeHexBar(x, y, w, h, 11, theme::rgba(0xFF, 0xFF, 0xFF, 170), 1.0f, 0.32f);

            float cy = y + h / 2.0f;
            render.fillHexagon(x + 12, cy, 9, accent, darken(accent), 0.33f);
            render.strokeHexagon(x + 12, cy, 9, theme::White, 1.0f, 0.34f);
            render.drawTextShadow(x + 12 - render.textWidth(buffer, 0.3f) / 2.0f, cy - 4, buffer,
                                  theme::White, theme::Shadow, 0.3f);

            render.drawTextShadow(x + 28, y + 6, data.name.substr(0, 30), theme::White, theme::Shadow, 0.4f);

            snprintf(buffer, sizeof(buffer), "%.2f%%", (double)data.clears[difficulty]);
            render.drawTextShadow(x + w - 20 - render.textWidth(buffer, 0.32f), y + 7, buffer, theme::White,
                                  theme::Shadow, 0.32f);
        }
    }

    // The footer: where the selection is in the list, and the controls
    if (!charts.empty())
    {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "%03d", selection + 1);
        float numberWidth = render.textWidth(buffer, 0.8f);
        render.drawText(8, 214, buffer, theme::Navy, 0.8f);

        snprintf(buffer, sizeof(buffer), "/%d songs", (int)charts.size());
        render.drawText(12 + numberWidth, 224, buffer, theme::Navy, 0.38f);
    }

    render.drawText(ScreenWidth - 8 - render.textWidth("A PLAY   Y SORT", 0.34f), 214, "A PLAY   Y SORT",
                    theme::Navy, 0.34f);
    render.drawText(ScreenWidth - 8 - render.textWidth("D-PAD SELECT", 0.34f), 226, "D-PAD SELECT",
                    theme::Navy, 0.34f);

    render.endBottom();
}

void Game::drawPauseMenu(bool canResume)
{
    static const char *items[4] = { "Resume Game", "Retry", "Lag Config", "Return to Song List" };

    render.drawPanel(40, 28, 240, 128, theme::PanelDeep, theme::Cyan);
    render.drawText(54, 34, "// PAUSED", theme::Cyan);
    render.fillRect(52, 52, 216, 1, theme::withAlpha(theme::Cyan, 90), 0.33f);

    for (int i = 0; i < 4; i++)
    {
        // The game cannot be resumed once the lag config was changed
        if (i == 0 && !canResume)
            continue;

        float y = 60 + (float)i * 24.0f;
        bool selected = (i == pauseItem);

        if (selected)
        {
            render.fillGradientH(50, y - 3, 220, 20, theme::withAlpha(theme::Cyan, 90),
                                 theme::withAlpha(theme::Cyan, 8), 0.33f);
            render.fillRect(50, y - 3, 3, 20, theme::Cyan, 0.34f);
        }

        render.drawText(62, y, items[i], selected ? theme::Ice : theme::Dim);
    }

    char buffer[64];
    snprintf(buffer, sizeof(buffer), "<%05d>", lagConfigMs);
    render.drawText(190, 108, buffer, pauseItem == 2 ? theme::Magenta : theme::Dim);
}

void Game::drawResults()
{
    const Results &results = engine.getResults();
    SongData &data = database.song(atoi(currentId.c_str()));

    char buffer[128];

    // The song that was played
    snprintf(buffer, sizeof(buffer), "%s - %s", SongDatabase::difficultyName(currentDifficulty),
             data.name.c_str());
    render.drawPanel(4, 2, ScreenWidth - 8, 20, theme::PanelFill, theme::Cyan);
    render.drawText(12, 5, buffer, theme::Ice);

    uint8_t rank = SongDatabase::calculateRank(results, currentDifficulty, engine.currentLife() == 0);

    // The clear banner is cyan for a perfect play and red when it was not
    // cleared, and green otherwise
    uint32_t bannerColour = rank == 4 ? theme::Gold : (rank == 0 ? theme::Alert : theme::Mint);

    if (rank == 0)
        render.drawTextCentered(ScreenWidth / 2, 30, "NOT CLEAR...", bannerColour);
    else
        render.drawTextCentered(ScreenWidth / 2, 30, rank == 4 ? "PERFECT CLEAR!" : "CLEAR!", bannerColour);

    render.fillGradientH(40, 46, 120, 1, theme::withAlpha(bannerColour, 0), bannerColour, 0.33f);
    render.fillGradientH(160, 46, 120, 1, bannerColour, theme::withAlpha(bannerColour, 0), 0.33f);

    const float tableWidth = 202;
    const float labelX = ((float)ScreenWidth - tableWidth) / 2.0f;
    const float centerRowRight = labelX + 112;
    const float rightRowRight = labelX + tableWidth;
    const float tableTop = 56;
    const float rowHeight = 14;
    const float headerGap = 8;
    const float sectionGap = 4;
    const float rowsTop = tableTop + rowHeight + headerGap;

    // The table sits in a panel of its own
    render.drawPanel(labelX - 10, tableTop - 6, tableWidth + 20, 176, theme::PanelFill, theme::Cyan);

    // Draws a value against the right edge of a column
    auto drawValue = [&](float right, float y, const char *text, uint32_t colour = theme::Ice)
    {
        render.drawText(right - render.textWidth(text), y, text, colour);
    };

    // The dividers between the sections of the table
    const uint32_t divider = theme::withAlpha(theme::Cyan, 80);
    render.fillRect(labelX, tableTop + rowHeight + 2, tableWidth, 1, divider, 0.33f);
    render.fillRect(labelX, rowsTop + rowHeight * 5 + 1, tableWidth, 1, divider, 0.33f);
    render.fillRect(labelX, rowsTop + rowHeight * 8 + sectionGap + 1, tableWidth, 1,
                    theme::withAlpha(theme::Magenta, 140), 0.33f);

    // The rank and clear percentage are the first row of the table
    static const char *rankNames[5] = { "DROPxOUT", "STANDARD", "GREAT", "EXCELLENT", "PERFECT" };
    render.drawText(labelX, tableTop, rankNames[rank], bannerColour);

    snprintf(buffer, sizeof(buffer), "%.2f%%", results.clear);
    drawValue(rightRowRight, tableTop, buffer, bannerColour);

    // The judgements, which are named by their icons
    static const Texture judgements[5] = { TextureCool, TextureFine, TextureSafe, TextureSad, TextureMiss };
    uint32_t counts[5] = { results.cools, results.fines, results.safes, results.sads, results.misses };

    for (int i = 0; i < 5; i++)
    {
        float y = rowsTop + rowHeight * i;
        render.drawTexture(judgements[i], labelX, y + 2);

        snprintf(buffer, sizeof(buffer), "%lu", (unsigned long)counts[i]);
        drawValue(centerRowRight, y, buffer);

        snprintf(buffer, sizeof(buffer), "%.2f%%",
                 results.total ? 100.0f * counts[i] / results.total : 0.0f);
        drawValue(rightRowRight, y, buffer, theme::Dim);
    }

    // The rest of the statistics
    static const char *statistics[4] = { "COMBO", "HOLD", "SLIDE", "SCORE" };
    uint32_t values[4] = { results.comboMax, results.scoreHold, results.scoreSlide, engine.score() };

    for (int i = 0; i < 4; i++)
    {
        // The score is set apart from the statistics above it
        float y = rowsTop + rowHeight * (5 + i) + sectionGap + (i == 3 ? sectionGap : 0.0f);
        render.drawText(labelX, y, statistics[i], i == 3 ? theme::Magenta : theme::Dim);

        snprintf(buffer, sizeof(buffer), "%lu", (unsigned long)values[i]);
        drawValue(rightRowRight, y, buffer, i == 3 ? theme::Gold : theme::Ice);
    }
}

} // namespace p3ds
