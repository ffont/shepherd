/*
  ==============================================================================

    FreesoundClient.h

    Sounds from Freesound (freesound.org) for the audio clips: text searches
    with filters (license, duration and any field of FreesoundFilters.h), the
    sounds' waveform images, their previews (decoded, to play them) and their
    download: the original file if logged in and "prefer full quality" is on,
    the high quality MP3 preview otherwise.

    Logging in (OAuth2, see FreesoundAuth.h) keeps its tokens, with the
    preference, in the data location (freesound.json).

    The credentials of the Freesound API application are in
    FreesoundApiKey.h (not committed; see FreesoundApiKey.example.h).

    The requests run in background threads; the callbacks are called on the
    message thread (only while this object exists).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "FreesoundAuth.h"

struct FreesoundSound
{
    int id = -1;
    juce::String name, username, license, type, previewURL, imageURL;
    juce::String listenURL;  // The low quality preview (to listen to it in the list)
    double duration = 0.0;
    juce::int64 filesize = 0;
    int channels = 0, samplerate = 0;
    double bpm = 0.0;  // The tempo Freesound estimated (0 if none)

    static FreesoundSound fromJson (const juce::var& json);
    /** "CC0", "CC BY" or "CC BY-NC" (the license's short name). */
    juce::String licenseName() const;
};

/** A filter on any Freesound field (see FreesoundFilters.h): a value, or a range for numeric fields. */
struct FreesoundCustomFilter
{
    juce::String name;
    bool isRange = true;
    juce::String value, min, max;
    /** The filter in the API's syntax (e.g. pitch:[100 TO 200], loopable:true); empty if it has no value. */
    juce::String toFilterString() const;
};

struct FreesoundSearchOptions
{
    enum class License { any, cc0, commercial };
    juce::String query;
    License license = License::any;
    float minDuration = 0.0f, maxDuration = 0.0f;  // 0: no limit
    juce::String sort = "score";                    // score, downloads_desc, rating_desc, created_desc, duration_asc...
    std::vector<FreesoundCustomFilter> filters;
    int page = 1;
    static constexpr int defaultPageSize = 30;
    int pageSize = defaultPageSize;

    juce::String getFilter() const;
};

class FreesoundClient
{
public:
    explicit FreesoundClient (juce::File settingsFileToUse);
    ~FreesoundClient();

    static bool hasApiKey();
    static bool canLogIn();  // Built with a client ID

    using SearchCallback = std::function<void (std::vector<FreesoundSound> sounds, int numMatching, juce::String error)>;
    void search (const FreesoundSearchOptions& options, SearchCallback callback);
    /** "Just get me a sound": a random one of the sounds the search finds (a search for their number, then one for the
        sound at a random position). */
    void pickRandom (const FreesoundSearchOptions& options, std::function<void (FreesoundSound sound, juce::String error)> callback);

    /** The image (cached; the callback is called at once if it is). */
    void loadImage (const juce::String& url, std::function<void (juce::Image)> callback);

    /** The (low quality) preview of a sound, decoded (to play it). */
    using AudioCallback = std::function<void (std::shared_ptr<const juce::AudioBuffer<float>> audio, double sampleRate, juce::String error)>;
    void loadPreview (const FreesoundSound& sound, AudioCallback callback);

    /** Downloads a sound into a folder: its original file (logged in and preferring full quality) or its HQ MP3 preview. */
    using DownloadCallback = std::function<void (juce::File file, juce::String error)>;
    void download (const FreesoundSound& sound, const juce::File& folder, DownloadCallback callback,
                   std::function<void (float progress)> onProgress = nullptr);  // Progress 0 to 1, message thread
    bool willDownloadFullQuality() const { return isLoggedIn() && preferFullQuality; }

    // Logging in
    /** Starts a login (a new PKCE code verifier and state): the URL of the page where the user allows Shepherd. */
    juce::String startLogIn();
    /** Exchanges the code the user pasted (or the URL with it) for tokens, with the code verifier of the last startLogIn. */
    void logIn (const juce::String& pastedCode, std::function<void (juce::String error)> callback);
    void logOut();
    bool isLoggedIn() const { return tokens.isValid(); }
    juce::String getUsername() const { return username; }
    bool getPreferFullQuality() const { return preferFullQuality; }
    void setPreferFullQuality (bool shouldPrefer);

private:
    void load();
    void save();
    /** A valid access token (refreshed first, if it is about to expire). Background thread. */
    juce::String getAccessToken();
    template <typename Function> void onMessageThread (Function&& function);

    juce::File settingsFile;
    FreesoundAuth::Tokens tokens;  // Message thread (copied under the lock for the background threads)
    juce::CriticalSection tokensLock;
    juce::String username;
    FreesoundAuth::Login login;  // The login in progress
    bool preferFullQuality = true;
    std::map<juce::String, juce::Image> images;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Freesound").withNumberOfThreads (3) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreesoundClient)
};
