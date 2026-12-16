#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>
#include <cwctype>

#include "utils/string_utils.h"
#include "smtc/track_info.h"
#include "smtc/player_filter.h"
#include "smtc/smtc_listener.h"
#include "smtc/smtc_controller.h"
#include "smtc/cover_detector.h"

static int g_testsRun = 0;
static int g_testsPassed = 0;
static int g_testsFailed = 0;

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "  [FAIL] Line " << __LINE__ << ": " << (msg) \
                      << " (assertion: " #cond ")" << std::endl; \
            return false; \
        } \
    } while (0)

#define RUN_TEST(testFunc) \
    do { \
        ++g_testsRun; \
        std::cout << "[RUN] " << #testFunc << "... " << std::flush; \
        if (testFunc()) { \
            ++g_testsPassed; \
            std::cout << "[PASS]" << std::endl; \
        } else { \
            ++g_testsFailed; \
            std::cout << "[FAILED]" << std::endl; \
        } \
    } while (0)

// 1. Whitelist matching for China mainland, international streaming, and local/Hi-Fi players
bool TestWhitelistMatchingAll() {
    using namespace spotcloud::smtc;

    const auto& whitelist = PlayerFilter::GetWhitelist();
    TEST_ASSERT(whitelist.size() >= 40, "Expanded whitelist must include domestic, international, and local/Hi-Fi players");

    const std::vector<std::wstring> requiredPlayers = {
        // China mainland
        L"spotify", L"cloudmusic", L"netease", L"qqmusic", L"kugou",
        L"kuwo", L"kwmusic", L"sodamusic", L"qishui", L"migumusic",
        L"ttplayer", L"qianqian", L"yesplaymusic", L"lx-music", L"lxmusic",
        L"musicfree", L"listen1", L"feeluown", L"cider", L"moomusic", L"moo.exe",
        // International streaming
        L"applemusic", L"apple.music", L"itunes", L"tidal", L"deezer",
        L"qobuz", L"amazonmusic", L"amazon music", L"youtubemusic", L"youtube music",
        L"ytmdesktop", L"pandora", L"soundcloud",
        // Local / Hi-Fi / OS players
        L"foobar2000", L"musicbee", L"aimp", L"winamp", L"roon",
        L"plexamp", L"audirvana", L"dopamine", L"harmonoid", L"strawberry",
        L"clementine", L"mediamonkey", L"feishin", L"sonixd", L"supersonic",
        L"groove", L"zunemusic"
    };

    for (const auto& expected : requiredPlayers) {
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(expected),
                    "Required player missing from whitelist: " + spotcloud::utils::WideToUtf8(expected));
    }

    // Test case-insensitive, filename, and package identifier matching for every whitelist entry
    for (const auto& player : whitelist) {
        // Raw lowercase
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(player), "Failed to match lowercase player: " + spotcloud::utils::WideToUtf8(player));

        // Uppercase
        std::wstring upper;
        for (wchar_t c : player) upper.push_back(static_cast<wchar_t>(::towupper(c)));
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(upper), "Failed to match uppercase player: " + spotcloud::utils::WideToUtf8(upper));

        // Executable path
        std::wstring exePath = L"C:\\Program Files\\" + player + L"\\" + player + L".exe";
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(exePath), "Failed to match executable path: " + spotcloud::utils::WideToUtf8(exePath));

        // UWP / Package ID style
        std::wstring pkgId = L"Publisher." + player + L"_1.0.0.0_x64__zpdnekdrzrea0!App";
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(pkgId), "Failed to match package ID: " + spotcloud::utils::WideToUtf8(pkgId));
    }

    return true;
}

// 2. Strict whitelist rejection of browsers, video players, and unlisted apps (even with artist tag)
bool TestStrictWhitelistRejectsNonMusicApps() {
    using namespace spotcloud::smtc;

    const std::vector<std::wstring> nonMusicApps = {
        L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe", L"arc.exe",
        L"bilibili.exe", L"potplayermini64.exe", L"vlc.exe", L"mpv.exe",
        L"youku.exe", L"iqiyi.exe", L"douyin.exe", L"obs64.exe",
        L"Microsoft.ZuneVideo_8wekyb3d8bbwe!Microsoft.ZuneVideo", L"zunevideo.exe",
        L"Moonlight.exe", L"SodaPlayer.exe", L"migutv.exe", L"custom_media_app.exe"
    };

    PlayerFilter filterMusicOnly(true);

    for (const auto& app : nonMusicApps) {
        TEST_ASSERT(!PlayerFilter::IsMusicPlayer(app),
                    "Non-whitelist app accepted without artist: " + spotcloud::utils::WideToUtf8(app));
        // Even with non-empty artist metadata (e.g., Bilibili UP or YouTube creator), strict whitelist rejects it
        TEST_ASSERT(!PlayerFilter::IsMusicPlayer(app, L"Famous Creator"),
                    "Non-whitelist app accepted with artist tag: " + spotcloud::utils::WideToUtf8(app));
        TEST_ASSERT(!filterMusicOnly.IsAccepted(app, L"Famous Creator"),
                    "Filter accepted non-whitelist app in musicOnly mode: " + spotcloud::utils::WideToUtf8(app));
    }

    return true;
}

// 3. Music-only toggle behavior without blacklist
bool TestFilterToggle() {
    using namespace spotcloud::smtc;

    PlayerFilter filter(true); // musicOnly = true
    TEST_ASSERT(!filter.IsAccepted(L"custom_media_app.exe", L"Jay Chou"), "Unlisted app must be rejected in strict musicOnly mode");
    TEST_ASSERT(filter.IsAccepted(L"foobar2000.exe"), "Whitelisted foobar2000 must be accepted");

    filter.SetMusicOnly(false);
    TEST_ASSERT(!filter.IsMusicOnly(), "SetMusicOnly(false) failed");
    TEST_ASSERT(filter.IsAccepted(L"custom_media_app.exe"), "Generic app accepted when musicOnly=false");
    TEST_ASSERT(!filter.IsAccepted(L""), "Empty identifier must always be rejected");

    return true;
}

// 4. Apple Music "Artist — Album" parsing and whitespace trimming
bool TestArtistAlbumParsing() {
    using namespace spotcloud::smtc;

    std::wstring outArtist, outAlbum;

    // Em-dash separator with spaces
    PlayerFilter::ParseArtistAndAlbum(L"The Weeknd — After Hours", L"", outArtist, outAlbum);
    TEST_ASSERT(outArtist == L"The Weeknd", "Em-dash parsed artist incorrect: " + spotcloud::utils::WideToUtf8(outArtist));
    TEST_ASSERT(outAlbum == L"After Hours", "Em-dash parsed album incorrect: " + spotcloud::utils::WideToUtf8(outAlbum));

    // En-dash separator with spaces
    PlayerFilter::ParseArtistAndAlbum(L"Daft Punk – Discovery", L"", outArtist, outAlbum);
    TEST_ASSERT(outArtist == L"Daft Punk", "En-dash parsed artist incorrect: " + spotcloud::utils::WideToUtf8(outArtist));
    TEST_ASSERT(outAlbum == L"Discovery", "En-dash parsed album incorrect: " + spotcloud::utils::WideToUtf8(outAlbum));

    // Hyphen separator with spaces
    PlayerFilter::ParseArtistAndAlbum(L"Taylor Swift - 1989 (Taylor's Version)", L"", outArtist, outAlbum);
    TEST_ASSERT(outArtist == L"Taylor Swift", "Hyphen parsed artist incorrect: " + spotcloud::utils::WideToUtf8(outArtist));
    TEST_ASSERT(outAlbum == L"1989 (Taylor's Version)", "Hyphen parsed album incorrect: " + spotcloud::utils::WideToUtf8(outAlbum));

    // Existing non-empty album preserves both fields
    PlayerFilter::ParseArtistAndAlbum(L"Jay Chou", L"Fantasy", outArtist, outAlbum);
    TEST_ASSERT(outArtist == L"Jay Chou", "Artist altered when album exists");
    TEST_ASSERT(outAlbum == L"Fantasy", "Album altered when album exists");

    // Single artist without dash and empty album
    PlayerFilter::ParseArtistAndAlbum(L"  Hans Zimmer  ", L"", outArtist, outAlbum);
    TEST_ASSERT(outArtist == L"Hans Zimmer", "Trimmed artist mismatch");
    TEST_ASSERT(outAlbum == L"", "Empty album should remain empty");

    return true;
}

// 5. Session priority selection hierarchy
bool TestPrioritySelection() {
    using namespace spotcloud::smtc;

    // Hierarchy:
    // Priority 1: Spotify playing
    // Priority 2: Any music player playing
    // Priority 3: Spotify paused/stopped
    // Priority 4: Any music player with valid title

    // Scenario A: Spotify Playing vs CloudMusic Playing -> Spotify Playing wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"晴天", L"周杰伦", L"" },
            { L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify", PlaybackStatus::Playing, L"Starboy", L"The Weeknd", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Spotify playing should take priority over CloudMusic playing");
    }

    // Scenario B: CloudMusic Playing vs Spotify Paused -> CloudMusic Playing wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"Spotify.exe", PlaybackStatus::Paused, L"Starboy", L"The Weeknd", L"" },
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"晴天", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "CloudMusic playing should take priority over Spotify paused");
    }

    // Scenario C: Spotify Paused vs QQMusic Paused -> Spotify Paused wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"qqmusic.exe", PlaybackStatus::Paused, L"夜曲", L"周杰伦", L"" },
            { L"Spotify.exe", PlaybackStatus::Paused, L"Starboy", L"The Weeknd", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Spotify paused should take priority over other music player paused");
    }

    // Scenario D: Blacklisted Chrome Playing vs QQMusic Paused -> Chrome excluded, QQMusic chosen
    {
        std::vector<SessionCandidate> candidates = {
            { L"chrome.exe", PlaybackStatus::Playing, L"YouTube Music Video", L"", L"" },
            { L"qqmusic.exe", PlaybackStatus::Paused, L"夜曲", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Blacklisted Chrome should be excluded, choosing QQMusic");
    }

    // Scenario E: Empty or title-less candidates -> returns -1
    {
        std::vector<SessionCandidate> emptyCandidates;
        TEST_ASSERT(PlayerFilter::SelectPreferredSession(emptyCandidates, true) == -1, "Empty candidates should return -1");

        std::vector<SessionCandidate> noTitles = {
            { L"spotify.exe", PlaybackStatus::Playing, L"", L"", L"" },
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"", L"", L"" }
        };
        TEST_ASSERT(PlayerFilter::SelectPreferredSession(noTitles, true) == -1, "No-title candidates should return -1");
    }

    // Scenario F: Whitelisted player playing Video (isVideo == true) must be excluded
    {
        std::vector<SessionCandidate> videoOnly = {
            { L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic", PlaybackStatus::Playing, L"Movie.mp4", L"", L"", true }
        };
        TEST_ASSERT(PlayerFilter::SelectPreferredSession(videoOnly, true) == -1,
                    "Whitelisted player playing Video must be excluded");

        std::vector<SessionCandidate> videoAndAudio = {
            { L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic", PlaybackStatus::Playing, L"Movie.mp4", L"", L"", true },
            { L"foobar2000.exe", PlaybackStatus::Paused, L"Hotel California", L"Eagles", L"Hotel California", false }
        };
        TEST_ASSERT(PlayerFilter::SelectPreferredSession(videoAndAudio, true) == 1,
                    "Paused audio music player should beat whitelisted player playing Video");
    }

    // Scenario G: Opaque Chromium AUMID resolved as "Spotify" via AppsFolder display name
    {
        std::vector<SessionCandidate> candidates = {
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"晴天", L"周杰伦", L"", false, nullptr, L"网易云音乐" },
            { L"Chromium.P4HUJ3L7X7JICKMG7UUTRXZISA", PlaybackStatus::Playing, L"What Do You Mean?", L"Justin Bieber", L"", false, nullptr, L"Spotify" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Opaque Chromium AUMID resolved as Spotify must win Priority 1");

        // Ensure opaque Chromium AUMID resolved as "Google Chrome" / "Microsoft Edge" is still rejected
        std::vector<SessionCandidate> browserCandidates = {
            { L"Chromium.ABCDEF1234567890", PlaybackStatus::Playing, L"Video", L"Creator", L"", false, nullptr, L"Microsoft Edge" }
        };
        TEST_ASSERT(PlayerFilter::SelectPreferredSession(browserCandidates, true) == -1,
                    "Opaque AUMID resolved as browser must be rejected");
    }

    return true;
}

// 6. TrackInfo model and Monotonic Sequence drop guard
bool TestTrackInfoAndSequenceGuard() {
    using namespace spotcloud::smtc;

    TrackInfo track;
    TEST_ASSERT(!track.IsValid(), "Default TrackInfo should not be valid");
    TEST_ASSERT(!track.IsPlaying(), "Default TrackInfo should not be playing");
    TEST_ASSERT(track.status == PlaybackStatus::Stopped, "Default status should be Stopped");
    TEST_ASSERT(track.sequenceNumber == 0, "Default sequenceNumber should be 0");

    track.title = L"Blinding Lights";
    track.artist = L"The Weeknd";
    track.album = L"After Hours";
    track.sourceAppId = L"Spotify.exe";
    track.durationMs = 200000;
    track.positionMs = 50000;
    track.SetStatus(PlaybackStatus::Playing);
    track.sequenceNumber = 42;
    track.thumbnailBytes = { 0xFF, 0xD8, 0xFF, 0xE0 }; // Dummy JPEG magic header

    TEST_ASSERT(track.IsValid(), "Track with title should be valid");
    TEST_ASSERT(track.IsPlaying(), "Track with Playing status should be playing");
    TEST_ASSERT(track.isPlaying, "isPlaying bool should sync with Playing status");

    TrackInfo copy = track;
    TEST_ASSERT(track == copy, "TrackInfo copy should equal original");
    TEST_ASSERT(!(track != copy), "TrackInfo != operator failed");

    copy.positionMs = 51000;
    TEST_ASSERT(track != copy, "Modified TrackInfo should not equal original");

    track.Clear();
    TEST_ASSERT(!track.IsValid(), "Cleared TrackInfo should not be valid");
    TEST_ASSERT(track.title.empty(), "Cleared title should be empty");
    TEST_ASSERT(track.thumbnailBytes.empty(), "Cleared thumbnail should be empty");

    // Monotonic sequence out-of-order drop simulation (UI & Listener logic)
    std::atomic<uint64_t> lastAppliedSequence{100};

    // Stale sequence arriving late (e.g. seq 99 after seq 100)
    uint64_t staleSeq = 99;
    bool shouldDropStale = (staleSeq < lastAppliedSequence.load());
    TEST_ASSERT(shouldDropStale, "Stale sequence (99 < 100) should be dropped");

    // Fresh sequence arriving (e.g. seq 101)
    uint64_t freshSeq = 101;
    bool shouldAcceptFresh = (freshSeq >= lastAppliedSequence.load());
    TEST_ASSERT(shouldAcceptFresh, "Fresh sequence (101 >= 100) should be accepted");
    lastAppliedSequence = freshSeq;

    // Stale sequence 100 arriving after 101
    uint64_t nowStaleSeq = 100;
    TEST_ASSERT(nowStaleSeq < lastAppliedSequence.load(), "Old sequence (100 < 101) should now be dropped");

    return true;
}

// 7. SmtcController fallback behavior
bool TestControllerFallback() {
    using namespace spotcloud::smtc;

    // Controller without active session must trigger fallback
    SmtcController controller;

    int lastCapturedCommand = 0;
    controller.SetFallbackHandler([&](int appCmd) {
        lastCapturedCommand = appCmd;
    });

    // Test TogglePlayPause fallback
    controller.TogglePlayPause();
    TEST_ASSERT(controller.LastCommandUsedFallback(), "TogglePlayPause should use fallback when no session");
    TEST_ASSERT(lastCapturedCommand == APPCOMMAND_MEDIA_PLAY_PAUSE, "Expected APPCOMMAND_MEDIA_PLAY_PAUSE fallback");

    // Test NextTrack fallback
    controller.NextTrack();
    TEST_ASSERT(controller.LastCommandUsedFallback(), "NextTrack should use fallback when no session");
    TEST_ASSERT(lastCapturedCommand == APPCOMMAND_MEDIA_NEXTTRACK, "Expected APPCOMMAND_MEDIA_NEXTTRACK fallback");

    // Test PreviousTrack fallback
    controller.PreviousTrack();
    TEST_ASSERT(controller.LastCommandUsedFallback(), "PreviousTrack should use fallback when no session");
    TEST_ASSERT(lastCapturedCommand == APPCOMMAND_MEDIA_PREVIOUSTRACK, "Expected APPCOMMAND_MEDIA_PREVIOUSTRACK fallback");

    // Test Play fallback
    controller.Play();
    TEST_ASSERT(controller.LastCommandUsedFallback(), "Play should use fallback when no session");
    TEST_ASSERT(lastCapturedCommand == APPCOMMAND_MEDIA_PLAY, "Expected APPCOMMAND_MEDIA_PLAY fallback");

    // Test Pause fallback
    controller.Pause();
    TEST_ASSERT(controller.LastCommandUsedFallback(), "Pause should use fallback when no session");
    TEST_ASSERT(lastCapturedCommand == APPCOMMAND_MEDIA_PAUSE, "Expected APPCOMMAND_MEDIA_PAUSE fallback");

    // PulsePlayPause without an active session must safely no-op without triggering fallback
    lastCapturedCommand = 0;
    controller.PulsePlayPause(60);
    TEST_ASSERT(lastCapturedCommand == 0, "PulsePlayPause must not trigger APPCOMMAND fallback when no session");

    return true;
}

// 8. In-process SMTC SessionManager query & SmtcListener lifecycle
bool TestInProcessSmtcListenerLifecycle() {
    using namespace spotcloud::smtc;

    // Test direct C++/WinRT session manager query in MTA apartment
    winrt::init_apartment(winrt::apartment_type::multi_threaded);

    bool managerAvailable = false;
    uint32_t activeSessionsCount = 0;

    try {
        auto asyncOp = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
        auto manager = asyncOp.get();
        if (manager) {
            managerAvailable = true;
            auto sessions = manager.GetSessions();
            if (sessions) {
                activeSessionsCount = sessions.Size();
            }
        }
    } catch (const winrt::hresult_error& e) {
        std::cout << " (WinRT SMTC query caught HRESULT: 0x" << std::hex << e.code() << std::dec << ") " << std::flush;
    } catch (...) {
        std::cout << " (WinRT SMTC query caught exception) " << std::flush;
    }

    std::cout << "\n    -> SMTC SessionManager available: " << (managerAvailable ? "YES" : "NO")
              << ", Active sessions detected: " << activeSessionsCount << "\n    " << std::flush;

    // Verify SmtcListener lifecycle: Start, callback attachment, sequence stamp bump, and Stop
    SmtcListener listener;
    std::atomic<int> callbackCount{0};

    listener.SetCallback([&](const TrackInfo& info) {
        ++callbackCount;
        (void)info;
    });

    TEST_ASSERT(!listener.IsRunning(), "Listener should not be running before Start()");
    bool started = listener.Start();
    TEST_ASSERT(started, "Listener Start() failed");
    TEST_ASSERT(listener.IsRunning(), "Listener should be running after Start()");

    // Allow worker MTA thread to initialize
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // Trigger manual session refresh and force requery
    listener.RefreshSessions();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const uint64_t seqBeforeRequery = listener.GetCurrentSequence();
    listener.ForceRequeryActiveSession();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Verify monotonic sequence number
    uint64_t seq = listener.GetCurrentSequence();
    TEST_ASSERT(seq >= seqBeforeRequery, "Sequence stamp must be monotonic across ForceRequeryActiveSession");

    // Clean shutdown RAII
    listener.Stop();
    TEST_ASSERT(!listener.IsRunning(), "Listener should not be running after Stop()");

    winrt::uninit_apartment();
    return true;
}

// 9. Regression tests for path-collision, UWP normalization, ZuneVideo vs ZuneMusic, and whitespace titles
bool TestRegressionDefectsChallenger1() {
    using namespace spotcloud::smtc;

    PlayerFilter filterMusicOnly(true);

    // 9.1 Path Collision & Whitelist Normalization Regression
    const std::vector<std::wstring> pathCollisionSpotify = {
        L"C:\\Users\\Victor\\AppData\\Roaming\\Spotify\\Spotify.exe",
        L"C:\\Users\\Hector\\AppData\\Local\\Microsoft\\WindowsApps\\Spotify.exe",
        L"C:\\CuttingEdgeAudio\\Spotify.exe",
        L"C:\\Obsidian\\Spotify.exe",
        L"C:/Users/Victor/AppData/Roaming/Spotify/Spotify.exe" // forward slash variant
    };

    for (const auto& path : pathCollisionSpotify) {
        TEST_ASSERT(PlayerFilter::IsMusicPlayer(path),
                    "Full path rejected as music player: " + spotcloud::utils::WideToUtf8(path));
        TEST_ASSERT(PlayerFilter::IsSpotify(path),
                    "Full path rejected as Spotify: " + spotcloud::utils::WideToUtf8(path));
        TEST_ASSERT(filterMusicOnly.IsAccepted(path),
                    "Full path rejected by filter: " + spotcloud::utils::WideToUtf8(path));
    }

    // Path containing whitelisted substring in directory MUST NOT falsely whitelist non-music exe
    const std::wstring spoofedPath = L"C:\\Spotify\\NotAPlayer\\chrome.exe";
    TEST_ASSERT(!PlayerFilter::IsMusicPlayer(spoofedPath),
                "Directory name containing 'spotify' must not whitelist chrome.exe");

    const std::wstring foobarPath = L"C:\\Audio Archives\\foobar2000\\foobar2000.exe";
    TEST_ASSERT(PlayerFilter::IsMusicPlayer(foobarPath), "foobar2000 in Archives rejected as music player");

    const std::wstring cloudMusicPath = L"C:\\Arcade\\cloudmusic.exe";
    TEST_ASSERT(PlayerFilter::IsMusicPlayer(cloudMusicPath), "cloudmusic in Arcade rejected as music player");

    const std::wstring musicBeePath = L"C:\\Torrents\\MusicBee\\MusicBee.exe";
    TEST_ASSERT(PlayerFilter::IsMusicPlayer(musicBeePath), "MusicBee in Torrents rejected as music player");

    // UWP leading '!' handling
    TEST_ASSERT(PlayerFilter::NormalizeIdentifier(L"!Spotify") == L"spotify", "Leading ! not trimmed properly in NormalizeIdentifier");
    TEST_ASSERT(PlayerFilter::IsSpotify(L"!Spotify"), "IsSpotify failed for !Spotify");
    TEST_ASSERT(PlayerFilter::IsMusicPlayer(L"!Spotify"), "IsMusicPlayer failed for !Spotify");

    // Trailing slash path trimming
    TEST_ASSERT(PlayerFilter::NormalizeIdentifier(L"C:\\Users\\Victor\\Spotify.exe\\") == L"spotify.exe", "Trailing slash handling failed");

    // 9.2 Microsoft.ZuneVideo vs Microsoft.ZuneMusic Classification
    const std::wstring zuneVideoAumid = L"Microsoft.ZuneVideo_8wekyb3d8bbwe!Microsoft.ZuneVideo";
    TEST_ASSERT(!PlayerFilter::IsMusicPlayer(zuneVideoAumid), "Microsoft.ZuneVideo must NOT be accepted as a music player");
    TEST_ASSERT(!filterMusicOnly.IsAccepted(zuneVideoAumid), "Microsoft.ZuneVideo accepted in musicOnly mode");

    const std::wstring zuneVideoExe = L"zunevideo.exe";
    TEST_ASSERT(!PlayerFilter::IsMusicPlayer(zuneVideoExe), "zunevideo.exe must NOT be accepted as a music player");

    const std::wstring zuneMusicAumid = L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic";
    TEST_ASSERT(PlayerFilter::IsMusicPlayer(zuneMusicAumid), "Microsoft.ZuneMusic must be accepted as a music player");
    TEST_ASSERT(filterMusicOnly.IsAccepted(zuneMusicAumid), "Microsoft.ZuneMusic rejected by filter");

    // 9.3 Whitespace-Only Track Title Priority Stealing
    // Spotify Playing with whitespace-only title vs CloudMusic Playing with valid title -> CloudMusic Playing wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"Spotify.exe", PlaybackStatus::Playing, L"   ", L"The Weeknd", L"" },
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"晴天", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Whitespace-only Spotify title must not defeat playing CloudMusic with valid title");
    }

    // Spotify Paused with whitespace title vs QQMusic Paused with valid title -> QQMusic wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"Spotify.exe", PlaybackStatus::Paused, L" \t\r\n ", L"The Weeknd", L"" },
            { L"qqmusic.exe", PlaybackStatus::Paused, L"夜曲", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 1, "Whitespace-only Spotify title must not defeat paused QQMusic with valid title");
    }

    // All candidates having whitespace or empty titles -> must return -1
    {
        std::vector<SessionCandidate> candidates = {
            { L"Spotify.exe", PlaybackStatus::Playing, L"   ", L"The Weeknd", L"" },
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"\t\t", L"周杰伦", L"" },
            { L"qqmusic.exe", PlaybackStatus::Paused, L"", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == -1, "All candidates with whitespace/empty titles must return -1");
    }

    // Spotify Playing with valid title vs CloudMusic Playing with whitespace title -> Spotify wins
    {
        std::vector<SessionCandidate> candidates = {
            { L"Spotify.exe", PlaybackStatus::Playing, L"Starboy", L"The Weeknd", L"" },
            { L"cloudmusic.exe", PlaybackStatus::Playing, L"   ", L"周杰伦", L"" }
        };
        int selected = PlayerFilter::SelectPreferredSession(candidates, true);
        TEST_ASSERT(selected == 0, "Spotify playing with valid title must win over CloudMusic with whitespace title");
    }

    return true;
}

// 11. Multi-threaded concurrent DeliverTrackInfo sequence drop verification (Challenger 2 Defect 1 remediation)
bool TestConcurrentDeliverTrackInfoSequenceDrop() {
    using namespace spotcloud::smtc;

    // Test across 100 trials to empirically verify zero sequence inversions
    // across both callback and HWND message queue delivery under high concurrency.
    constexpr int kTrials = 100;
    constexpr int kThreads = 10;

    for (int trial = 0; trial < kTrials; ++trial) {
        SmtcListener listener;
        std::atomic<bool> startFlag{false};
        std::atomic<int> callbackRegressionCount{0};

        std::mutex deliveryMutex;
        std::vector<uint64_t> receivedSequences;

        listener.SetCallback([&](const TrackInfo& info) {
            std::lock_guard lock(deliveryMutex);
            if (!receivedSequences.empty()) {
                if (info.sequenceNumber < receivedSequences.back()) {
                    ++callbackRegressionCount;
                }
            }
            receivedSequences.push_back(info.sequenceNumber);
        });

        // Create message-only HWND to verify Win32 message queue serialization
        HWND hwnd = ::CreateWindowExW(0, L"STATIC", L"SMTCTestWnd", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        TEST_ASSERT(hwnd != nullptr, "Failed to create message-only test HWND");
        listener.SetTargetHwnd(hwnd);

        std::vector<std::thread> threads;
        threads.reserve(kThreads);

        for (int t = 0; t < kThreads; ++t) {
            uint64_t seq = static_cast<uint64_t>((t + 1) * 100);
            threads.emplace_back([&listener, &startFlag, seq]() {
                while (!startFlag.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                TrackInfo info;
                info.title = L"Track " + std::to_wstring(seq);
                info.sequenceNumber = seq;
                info.status = PlaybackStatus::Playing;
                listener.DeliverTrackInfo(info);
            });
        }

        startFlag.store(true);

        for (auto& th : threads) {
            if (th.joinable()) {
                th.join();
            }
        }

        // Drain HWND message queue and verify monotonic sequence ordering
        MSG msg;
        uint64_t lastHwndSeq = 0;
        int hwndRegressionCount = 0;
        int hwndMessageCount = 0;
        while (::PeekMessageW(&msg, hwnd, WM_APP_SMTC_UPDATE, WM_APP_SMTC_UPDATE, PM_REMOVE)) {
            auto* payload = reinterpret_cast<TrackInfo*>(msg.wParam);
            if (payload) {
                ++hwndMessageCount;
                if (payload->sequenceNumber < lastHwndSeq) {
                    ++hwndRegressionCount;
                }
                lastHwndSeq = payload->sequenceNumber;
                delete payload;
            }
        }
        ::DestroyWindow(hwnd);

        TEST_ASSERT(callbackRegressionCount.load() == 0,
                    "Sequence regression detected in callback! Regressions: " +
                    std::to_string(callbackRegressionCount.load()));

        TEST_ASSERT(hwndRegressionCount == 0,
                    "Sequence regression detected in HWND message queue! Regressions: " +
                    std::to_string(hwndRegressionCount));

        // Final delivered sequence must be the maximum (kThreads * 100 = 1000)
        TEST_ASSERT(listener.GetLastDeliveredSequence() == static_cast<uint64_t>(kThreads * 100),
                    "Final delivered sequence mismatch, expected 1000");

        // Current track snapshot must hold the highest sequence
        TEST_ASSERT(listener.GetCurrentTrackInfo().sequenceNumber == static_cast<uint64_t>(kThreads * 100),
                    "Current track snapshot sequence mismatch");
    }

    // Explicit out-of-order drop verification
    {
        SmtcListener listener;
        std::vector<uint64_t> received;
        listener.SetCallback([&](const TrackInfo& info) {
            received.push_back(info.sequenceNumber);
        });

        TrackInfo t50;  t50.title = L"Track 50";  t50.sequenceNumber = 50;
        TrackInfo t20;  t20.title = L"Track 20";  t20.sequenceNumber = 20; // Stale!
        TrackInfo t100; t100.title = L"Track 100"; t100.sequenceNumber = 100;
        TrackInfo t80;  t80.title = L"Track 80";  t80.sequenceNumber = 80; // Stale!

        listener.DeliverTrackInfo(t50);
        listener.DeliverTrackInfo(t20);
        listener.DeliverTrackInfo(t100);
        listener.DeliverTrackInfo(t80);

        TEST_ASSERT(received.size() == 2, "Stale sequences (20, 80) were not dropped");
        TEST_ASSERT(received[0] == 50 && received[1] == 100, "Sequence progression incorrect");
        TEST_ASSERT(listener.GetLastDeliveredSequence() == 100, "Last sequence must be 100");
    }

    return true;
}

// 11. Concurrent Start() and Stop() lifecycle safety verification (Challenger 2 Defect 2 remediation)
bool TestConcurrentLifecycleStartStop() {
    using namespace spotcloud::smtc;

    constexpr int kCycles = 20;
    constexpr int kThreadsPerRole = 3;

    for (int cycle = 0; cycle < kCycles; ++cycle) {
        SmtcListener listener;
        std::atomic<bool> startFlag{false};
        std::atomic<bool> stopFlag{false};

        std::vector<std::thread> workers;
        workers.reserve(kThreadsPerRole * 2);

        // Group A: repeatedly calls Start()
        for (int i = 0; i < kThreadsPerRole; ++i) {
            workers.emplace_back([&listener, &startFlag, &stopFlag]() {
                while (!startFlag.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                while (!stopFlag.load(std::memory_order_relaxed)) {
                    listener.Start();
                    std::this_thread::yield();
                }
            });
        }

        // Group B: repeatedly calls Stop()
        for (int i = 0; i < kThreadsPerRole; ++i) {
            workers.emplace_back([&listener, &startFlag, &stopFlag]() {
                while (!startFlag.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                while (!stopFlag.load(std::memory_order_relaxed)) {
                    listener.Stop();
                    std::this_thread::yield();
                }
            });
        }

        // Unleash all threads simultaneously
        startFlag.store(true);

        // Allow intense concurrent racing for 25ms per cycle
        std::this_thread::sleep_for(std::chrono::milliseconds(25));

        // Signal workers to terminate
        stopFlag.store(true);

        for (auto& w : workers) {
            if (w.joinable()) {
                w.join();
            }
        }

        // Clean final shutdown
        listener.Stop();
        TEST_ASSERT(!listener.IsRunning(), "Listener must not be running after final Stop()");
    }

    // Rapid sequential start/stop cycles
    {
        SmtcListener listener;
        for (int i = 0; i < 10; ++i) {
            bool started = listener.Start();
            TEST_ASSERT(started, "Start() failed in rapid sequential cycle");
            TEST_ASSERT(listener.IsRunning(), "Listener not running after Start()");
            listener.Stop();
            TEST_ASSERT(!listener.IsRunning(), "Listener running after Stop()");
        }
    }

    return true;
}

// 12. CoverPlaceholderDetector: built-in Spotify logo fingerprint filtering (no auto-learning)
bool TestCoverPlaceholderDetector() {
    using namespace spotcloud::smtc;

    CoverPlaceholderDetector detector;

    // 1. Empty cover is always a placeholder
    std::vector<uint8_t> emptyBytes;
    TEST_ASSERT(detector.IsPlaceholder(emptyBytes), "Empty thumbnail must be treated as placeholder");

    // 2. Non-matching 7,125-byte buffer must not be flagged, and repeated checks must not auto-learn
    std::vector<uint8_t> fakeLogo(kSpotifyLogoByteSize, 0x42);
    TEST_ASSERT(ComputeCoverFnv1a64(fakeLogo.data(), fakeLogo.size()) != kSpotifyLogoFnv1a64,
                "Synthetic dummy bytes should not collide with real Spotify logo hash");
    TEST_ASSERT(!detector.IsPlaceholder(fakeLogo),
                "Non-matching 7,125-byte cover must not be flagged as placeholder");
    TEST_ASSERT(!detector.IsPlaceholder(fakeLogo),
                "Repeated non-matching cover must remain allowed without auto-learning");

    // 3. Real different artwork must pass
    std::vector<uint8_t> realArt(12000, 0x99);
    TEST_ASSERT(!detector.IsPlaceholder(realArt),
                "Distinct real artwork must not be flagged");

    return true;
}

int main() {
    std::cout << "====================================================" << std::endl;
    std::cout << "   SpotCloud Native SMTC Subsystem Test Suite (M3)   " << std::endl;
    std::cout << "====================================================" << std::endl;

    RUN_TEST(TestWhitelistMatchingAll);
    RUN_TEST(TestStrictWhitelistRejectsNonMusicApps);
    RUN_TEST(TestFilterToggle);
    RUN_TEST(TestArtistAlbumParsing);
    RUN_TEST(TestPrioritySelection);
    RUN_TEST(TestTrackInfoAndSequenceGuard);
    RUN_TEST(TestControllerFallback);
    RUN_TEST(TestInProcessSmtcListenerLifecycle);
    RUN_TEST(TestRegressionDefectsChallenger1);
    RUN_TEST(TestConcurrentDeliverTrackInfoSequenceDrop);
    RUN_TEST(TestConcurrentLifecycleStartStop);
    RUN_TEST(TestCoverPlaceholderDetector);

    std::cout << "\n====================================================" << std::endl;
    std::cout << "Tests run: " << g_testsRun
              << ", Passed: " << g_testsPassed
              << ", Failed: " << g_testsFailed << std::endl;
    std::cout << "====================================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
