/*
 * ============================================================
 *  WAV Chord Generator
 *  - 1-minute output file
 *  - Chords of 3 simultaneous notes, each 10 seconds long
 *  - Random frequency interval between 1 and 600 Hz per note
 *  - Chord mode: fully aleatoric | share ≥1 note | share ≥2 notes
 *  - Wave types: sine, square, sawtooth, triangle, white noise
 *  - Filename auto-built from all frequencies used
 *  - Pure C++17, no external libraries
 * ============================================================
 */

#include <iostream>
#include <fstream>
#include <vector>
#include <array>
#include <string>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <limits>
#include <sstream>

// ── Constants ────────────────────────────────────────────────
constexpr int    SAMPLE_RATE   = 44100;
constexpr int    CHANNELS      = 1;
constexpr int    BITS          = 16;
constexpr double TOTAL_SEC     = 60.0;
constexpr double NOTE_SEC      = 10.0;
constexpr double FADE_SEC      = 0.015;   // 15 ms fade-in/out per note
constexpr int    MIN_FREQ      = 1;
constexpr int    MAX_FREQ      = 600;
constexpr int    NOTES_PER_CHD = 3;

// ── Helpers ──────────────────────────────────────────────────
static int randInt(int lo, int hi) {
    return lo + std::rand() % (hi - lo + 1);
}

static double randFreq() {
    return static_cast<double>(randInt(MIN_FREQ, MAX_FREQ));
}

// ── Wave generators (value in [-1, 1]) ───────────────────────
enum class WaveType { Sine, Square, Sawtooth, Triangle, Noise };

static double wave(WaveType wt, double freq, double t) {
    switch (wt) {
        case WaveType::Sine:
            return std::sin(2.0 * M_PI * freq * t);

        case WaveType::Square:
            return std::sin(2.0 * M_PI * freq * t) >= 0.0 ? 1.0 : -1.0;

        case WaveType::Sawtooth: {
            double p = freq * t;
            return 2.0 * (p - std::floor(p + 0.5));
        }

        case WaveType::Triangle: {
            double p = freq * t;
            return 2.0 * std::abs(2.0 * (p - std::floor(p + 0.5))) - 1.0;
        }

        case WaveType::Noise:
            (void)freq; (void)t;
            return (std::rand() / static_cast<double>(RAND_MAX)) * 2.0 - 1.0;
    }
    return 0.0;
}

// ── WAV writer ────────────────────────────────────────────────
static void writeLE16(std::ostream& o, uint16_t v) {
    o.put(static_cast<char>(v & 0xFF));
    o.put(static_cast<char>((v >> 8) & 0xFF));
}
static void writeLE32(std::ostream& o, uint32_t v) {
    o.put(static_cast<char>(v & 0xFF));
    o.put(static_cast<char>((v >> 8) & 0xFF));
    o.put(static_cast<char>((v >> 16) & 0xFF));
    o.put(static_cast<char>((v >> 24) & 0xFF));
}

static void writeWAVHeader(std::ostream& o, uint32_t dataBytes) {
    uint32_t byteRate   = SAMPLE_RATE * CHANNELS * (BITS / 8);
    uint16_t blockAlign = static_cast<uint16_t>(CHANNELS * (BITS / 8));

    o.write("RIFF", 4);
    writeLE32(o, 36 + dataBytes);
    o.write("WAVE", 4);
    o.write("fmt ", 4);
    writeLE32(o, 16);
    writeLE16(o, 1);                                        // PCM format
    writeLE16(o, static_cast<uint16_t>(CHANNELS));
    writeLE32(o, static_cast<uint32_t>(SAMPLE_RATE));
    writeLE32(o, byteRate);
    writeLE16(o, blockAlign);
    writeLE16(o, static_cast<uint16_t>(BITS));
    o.write("data", 4);
    writeLE32(o, dataBytes);
}

// ── Menu helper ───────────────────────────────────────────────
template<typename T>
static T readChoice(const std::string& prompt,
                    const std::vector<std::string>& options)
{
    std::cout << prompt << "\n";
    for (std::size_t i = 0; i < options.size(); ++i)
        std::cout << "  [" << (i + 1) << "] " << options[i] << "\n";
    std::cout << "  Choice: ";

    int c = 0;
    while (!(std::cin >> c) || c < 1 || c > static_cast<int>(options.size())) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "  Invalid. Enter 1-" << options.size() << ": ";
    }
    return static_cast<T>(c - 1);   // 0-based
}

// ── Main ──────────────────────────────────────────────────────
int main() {
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    std::cout << "\n";
    std::cout << "  ╔══════════════════════════════════════╗\n";
    std::cout << "  ║       WAV CHORD GENERATOR            ║\n";
    std::cout << "  ║  3 notes · 10 s/chord · 1 min total  ║\n";
    std::cout << "  ╚══════════════════════════════════════╝\n\n";

    // ── Wave type ─────────────────────────────────────────────
    WaveType waveType = static_cast<WaveType>(readChoice<int>(
        "1. Select wave type:",
        { "Sine", "Square", "Sawtooth", "Triangle", "White Noise" }
    ));

    // ── Chord mode ────────────────────────────────────────────
    enum class ChordMode { Aleatoric, OneShared, TwoShared };
    ChordMode chordMode = static_cast<ChordMode>(readChoice<int>(
        "\n2. Chord progression mode:",
        {
            "Fully aleatoric  (all 3 notes random each chord)",
            "At least 1 note shared with previous chord",
            "At least 2 notes shared with previous chord"
        }
    ));

    // ── Build chord sequence ──────────────────────────────────
    int numChords = static_cast<int>(TOTAL_SEC / NOTE_SEC); // 6 chords
    std::vector<std::array<double, NOTES_PER_CHD>> chords(numChords);

    // First chord: fully random
    for (double& f : chords[0]) f = randFreq();

    for (int c = 1; c < numChords; ++c) {
        auto& prev = chords[c - 1];
        auto& curr = chords[c];

        switch (chordMode) {
            case ChordMode::Aleatoric:
                for (double& f : curr) f = randFreq();
                break;

            case ChordMode::OneShared: {
                std::array<double, NOTES_PER_CHD> tmp = prev;
                for (int i = NOTES_PER_CHD - 1; i > 0; --i)
                    std::swap(tmp[i], tmp[randInt(0, i)]);
                curr[0] = tmp[0];       // share 1
                curr[1] = randFreq();
                curr[2] = randFreq();
                break;
            }

            case ChordMode::TwoShared: {
                std::array<double, NOTES_PER_CHD> tmp = prev;
                for (int i = NOTES_PER_CHD - 1; i > 0; --i)
                    std::swap(tmp[i], tmp[randInt(0, i)]);
                curr[0] = tmp[0];       // share 2
                curr[1] = tmp[1];
                curr[2] = randFreq();
                break;
            }
        }
    }

    // ── Auto-build filename from all frequencies ──────────────
    // Format:  f1-f2-f3.f1-f2-f3.f1-f2-f3....wav
    //          notes within a chord separated by  -
    //          chords separated by  .
    std::string filename;
    for (int c = 0; c < numChords; ++c) {
        if (c > 0) filename += ".";
        for (int n = 0; n < NOTES_PER_CHD; ++n) {
            if (n > 0) filename += "-";
            filename += std::to_string(static_cast<int>(std::round(chords[c][n])));
        }
    }
    filename += ".wav";

    // ── Print chord table ──────────────────────────────────────
    std::cout << "\n  Generated chord sequence:\n";
    std::cout << "  ┌────────┬──────────────────────────────────┐\n";
    std::cout << "  │ Chord  │  Note 1    Note 2    Note 3       │\n";
    std::cout << "  ├────────┼──────────────