/*
  ==============================================================================

    FreesoundClient.cpp

  ==============================================================================
*/

#include "FreesoundClient.h"
#include "FreesoundFilters.h"

// The credentials: FreesoundApiKey.h, or the build's definitions (SHEPHERD_FREESOUND_API_KEY in CMakeLists.txt)
#if ! defined (FREESOUND_API_KEY) && __has_include("FreesoundApiKey.h")
 #include "FreesoundApiKey.h"
#endif
#ifndef FREESOUND_API_KEY
 #define FREESOUND_API_KEY ""
#endif
#ifndef FREESOUND_CLIENT_ID
 #define FREESOUND_CLIENT_ID ""
#endif

namespace
{
    const juce::String apiBase = "https://freesound.org/apiv2";

    struct HttpResult
    {
        int status = 0;
        juce::MemoryBlock data;
        bool ok() const { return status >= 200 && status < 300; }
    };

    HttpResult get (const juce::URL& url, const juce::String& headers = {}, int timeoutMs = 20000)
    {
        HttpResult result;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (timeoutMs).withStatusCode (&result.status).withExtraHeaders (headers)
                           .withNumRedirectsToFollow (5);
        if (auto stream = url.createInputStream (options))
            stream->readIntoMemoryBlock (result.data);
        return result;
    }

    /** Downloads a file, streamed into it (JUCE's downloadToFile uses a background NSURLSession on iOS, which fails
        in the app and has no HTTP status). The progress (0 to 1, if the size is known) is called on this thread. */
    HttpResult downloadFile (juce::URL url, const juce::File& target, const std::atomic<bool>& keepGoing,
                             const juce::String& headers = {}, std::function<void (double)> progress = nullptr)
    {
        HttpResult result;
        target.deleteFile();
        juce::WebInputStream stream (url, false);
        stream.withExtraHeaders (headers).withConnectionTimeout (20000).withNumRedirectsToFollow (5);
        if (! stream.connect (nullptr))
            return result;
        result.status = stream.getStatusCode();
        if (! result.ok())
        {
            stream.readIntoMemoryBlock (result.data);  // The error's JSON
            return result;
        }
        const auto total = stream.getTotalLength();
        {
            juce::FileOutputStream out (target);
            if (! out.openedOk())
            {
                result.status = -1;
                return result;
            }
            juce::HeapBlock<char> buffer (65536);
            juce::int64 done = 0;
            while (! stream.isExhausted())
            {
                if (! keepGoing.load())
                {
                    result.status = 0;
                    break;
                }
                const int read = stream.read (buffer, 65536);
                if (read < 0 || (read == 0 && stream.isError()))
                {
                    result.status = 0;
                    break;
                }
                if (read == 0)
                {
                    if (total > 0 && done >= total)
                        break;
                    continue;
                }
                out.write (buffer, (size_t) read);
                done += read;
                if (progress != nullptr && total > 0)
                    progress ((double) done / (double) total);
            }
            out.flush();
            if (result.ok() && total > 0 && done < total)
                result.status = 0;  // Cut short
        }
        if (! result.ok())
            target.deleteFile();
        return result;
    }

    juce::String errorFor (const HttpResult& result)
    {
        if (result.status == 0)
            return "Could not connect to Freesound";
        if (result.status < 0)
            return "Could not write the file";
        const auto json = juce::JSON::parse (result.data.toString());
        const auto detail = json.getProperty ("detail", json.getProperty ("error", {})).toString();
        return "Freesound error " + juce::String (result.status) + (detail.isNotEmpty() ? ": " + detail : juce::String());
    }

    juce::String fileNameFor (const FreesoundSound& sound, const juce::String& extension)
    {
        auto name = sound.name;
        if (name.endsWithIgnoreCase ("." + extension))
            name = name.dropLastCharacters (extension.length() + 1);
        name = juce::File::createLegalFileName (name).replaceCharacters (" ", "_").substring (0, 60);
        return juce::String (sound.id) + "_" + name + "." + extension;
    }
}

//==============================================================================
FreesoundSound FreesoundSound::fromJson (const juce::var& json)
{
    FreesoundSound sound;
    sound.id = json.getProperty ("id", -1);
    sound.name = json.getProperty ("name", {}).toString();
    sound.username = json.getProperty ("username", {}).toString();
    sound.license = json.getProperty ("license", {}).toString();
    sound.type = json.getProperty ("type", {}).toString();
    sound.duration = json.getProperty ("duration", 0.0);
    sound.filesize = (juce::int64) json.getProperty ("filesize", 0);
    sound.channels = json.getProperty ("channels", 0);
    sound.samplerate = json.getProperty ("samplerate", 0);
    const auto bpm = json.getProperty ("bpm", {});  // Estimated by Freesound (null if it has none)
    sound.bpm = bpm.isInt() || bpm.isDouble() || bpm.isInt64() ? (double) bpm : 0.0;
    sound.previewURL = json.getProperty ("previews", {}).getProperty ("preview-hq-mp3", {}).toString();
    sound.listenURL = json.getProperty ("previews", {}).getProperty ("preview-lq-mp3", {}).toString();
    sound.imageURL = json.getProperty ("images", {}).getProperty ("waveform_m", {}).toString();
    return sound;
}

juce::String FreesoundSound::licenseName() const
{
    if (license.contains ("publicdomain") || license.contains ("Creative Commons 0") || license.contains ("/zero/"))
        return "CC0";
    if (license.contains ("by-nc") || license.contains ("NonCommercial"))
        return "CC BY-NC";
    if (license.contains ("sampling+"))
        return "Sampling+";
    if (license.contains ("/by/") || license.contains ("Attribution"))
        return "CC BY";
    return license;
}

juce::String FreesoundCustomFilter::toFilterString() const
{
    const auto* definition = findFreesoundFilterDefinition (name.toRawUTF8());
    if (definition == nullptr)
        return {};
    using Type = FreesoundFilterDefinition::Type;
    auto clean = [] (const juce::String& text) { return text.trim().removeCharacters ("\"[]"); };
    if (definition->type == Type::boolean)
    {
        const auto answer = clean (value).toLowerCase();
        if (answer != "yes" && answer != "no")
            return {};
        return name + ":" + (answer == "yes" ? "true" : "false");
    }
    if (isRange && definition->allowsRange())
    {
        if (clean (min).isEmpty() && clean (max).isEmpty())
            return {};
        auto bound = [&] (const juce::String& text) { return clean (text).isEmpty() ? juce::String ("*") : clean (text).removeCharacters (" "); };
        return name + ":[" + bound (min) + " TO " + bound (max) + "]";
    }
    if (clean (value).isEmpty())
        return {};
    if (definition->type == Type::numeric || definition->type == Type::integer)
        return name + ":" + clean (value).removeCharacters (" ");
    return name + ":\"" + clean (value) + "\"";
}

juce::String FreesoundSearchOptions::getFilter() const
{
    juce::StringArray parts;
    if (license == License::cc0)
        parts.add ("license:\"Creative Commons 0\"");
    else if (license == License::commercial)
        parts.add ("license:(\"Creative Commons 0\" OR \"Attribution\")");
    if (minDuration > 0.0f || maxDuration > 0.0f)
        parts.add ("duration:[" + juce::String (minDuration) + " TO " + (maxDuration > 0.0f ? juce::String (maxDuration) : juce::String ("*")) + "]");
    for (const auto& filter : filters)
        if (filter.toFilterString().isNotEmpty())
            parts.add (filter.toFilterString());
    return parts.joinIntoString (" ");
}

//==============================================================================
FreesoundClient::FreesoundClient (juce::File settingsFileToUse) : settingsFile (std::move (settingsFileToUse))
{
    load();
}

FreesoundClient::~FreesoundClient()
{
    alive->store (false);
    pool.removeAllJobs (true, 5000);
}

bool FreesoundClient::hasApiKey() { return juce::String (FREESOUND_API_KEY).isNotEmpty(); }
bool FreesoundClient::canLogIn() { return hasApiKey() && juce::String (FREESOUND_CLIENT_ID).isNotEmpty(); }

template <typename Function>
void FreesoundClient::onMessageThread (Function&& function)
{
    juce::MessageManager::callAsync ([alive = alive, function = std::forward<Function> (function)]() mutable
    {
        if (alive->load())
            function();
    });
}

void FreesoundClient::load()
{
    const auto json = juce::JSON::parse (settingsFile);
    tokens.accessToken = json.getProperty ("accessToken", {}).toString();
    tokens.refreshToken = json.getProperty ("refreshToken", {}).toString();
    tokens.expiresAtMs = (juce::int64) json.getProperty ("expiresAt", 0);
    username = json.getProperty ("username", {}).toString();
    preferFullQuality = json.getProperty ("preferFullQuality", true);
}

void FreesoundClient::save()
{
    auto* object = new juce::DynamicObject();
    {
        const juce::ScopedLock lock (tokensLock);
        object->setProperty ("accessToken", tokens.accessToken);
        object->setProperty ("refreshToken", tokens.refreshToken);
        object->setProperty ("expiresAt", tokens.expiresAtMs);
    }
    object->setProperty ("username", username);
    object->setProperty ("preferFullQuality", preferFullQuality);
    settingsFile.getParentDirectory().createDirectory();
    settingsFile.replaceWithText (juce::JSON::toString (juce::var (object)));
}

void FreesoundClient::setPreferFullQuality (bool shouldPrefer)
{
    preferFullQuality = shouldPrefer;
    save();
}

//==============================================================================
void FreesoundClient::search (const FreesoundSearchOptions& options, SearchCallback callback)
{
    if (! hasApiKey())
    {
        callback ({}, 0, "No Freesound API key in this build (see Source/freesound/FreesoundApiKey.example.h)");
        return;
    }
    auto url = juce::URL (apiBase + "/search/text/")
                   .withParameter ("query", options.query)
                   .withParameter ("fields", "id,name,username,license,type,duration,filesize,channels,samplerate,bpm,previews,images")
                   .withParameter ("page_size", juce::String (juce::jlimit (1, 150, options.pageSize)))
                   .withParameter ("page", juce::String (juce::jmax (1, options.page)))
                   .withParameter ("sort", options.sort)
                   .withParameter ("token", FREESOUND_API_KEY);
    if (options.getFilter().isNotEmpty())
        url = url.withParameter ("filter", options.getFilter());
    pool.addJob ([this, url, callback]
    {
        const auto result = get (url);
        std::vector<FreesoundSound> sounds;
        int count = 0;
        juce::String error;
        if (result.ok())
        {
            const auto json = juce::JSON::parse (result.data.toString());
            count = json.getProperty ("count", 0);
            if (const auto* results = json.getProperty ("results", {}).getArray())
                for (const auto& item : *results)
                    sounds.push_back (FreesoundSound::fromJson (item));
        }
        else
            error = result.status == 404 ? juce::String() : errorFor (result);  // 404: a page past the last
        onMessageThread ([callback, sounds = std::move (sounds), count, error]() mutable { callback (std::move (sounds), count, error); });
    });
}

void FreesoundClient::pickRandom (const FreesoundSearchOptions& options, std::function<void (FreesoundSound, juce::String)> callback)
{
    // How many sounds match (a page of 1), then the sound at a random position (its page, with pages of 1)
    auto first = options;
    first.page = 1;
    first.pageSize = 1;
    search (first, [this, options, callback] (std::vector<FreesoundSound> sounds, int numMatching, juce::String error)
    {
        if (sounds.empty() || numMatching <= 0)
        {
            callback ({}, error.isNotEmpty() ? error : juce::String ("No sounds match"));
            return;
        }
        auto pick = options;
        pick.pageSize = 1;
        pick.page = 1 + juce::Random::getSystemRandom().nextInt (numMatching);
        search (pick, [callback, fallback = sounds.front()] (std::vector<FreesoundSound> picked, int, juce::String)
        {
            callback (picked.empty() ? fallback : picked.front(), {});  // The first one if that page failed
        });
    });
}

void FreesoundClient::loadImage (const juce::String& url, std::function<void (juce::Image)> callback)
{
    if (url.isEmpty())
        return;
    if (auto it = images.find (url); it != images.end())
    {
        callback (it->second);
        return;
    }
    images[url] = {};  // Requested (once)
    pool.addJob ([this, url, callback]
    {
        const auto result = get (juce::URL (url), {}, 10000);
        auto image = result.ok() ? juce::ImageFileFormat::loadFrom (result.data.getData(), result.data.getSize()) : juce::Image();
        onMessageThread ([this, url, image, callback]
        {
            images[url] = image;
            if (image.isValid())
                callback (image);
        });
    });
}

void FreesoundClient::loadPreview (const FreesoundSound& sound, AudioCallback callback)
{
    const auto url = sound.listenURL.isNotEmpty() ? sound.listenURL : sound.previewURL;  // The smaller one (quicker)
    pool.addJob ([this, url, callback]
    {
        juce::String error;
        std::shared_ptr<juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0;
        const auto file = juce::File::createTempFile (".mp3");
        const auto result = downloadFile (juce::URL (url), file, *alive);
        if (result.ok())
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (file) })
            {
                const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
                audio = std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (1, length));
                reader->read (audio.get(), 0, length, 0, true, true);
                sampleRate = reader->sampleRate;
            }
            else
                error = "Could not decode the preview";
        }
        else
            error = errorFor (result);
        file.deleteFile();
        onMessageThread ([callback, audio, sampleRate, error] { callback (audio, sampleRate, error); });
    });
}

void FreesoundClient::download (const FreesoundSound& sound, const juce::File& folder, DownloadCallback callback,
                                std::function<void (float)> onProgress)
{
    const bool original = willDownloadFullQuality() && sound.type.isNotEmpty();
    pool.addJob ([this, sound, folder, callback, original, onProgress]
    {
        // The progress, on the message thread (at most every 2%)
        auto lastReported = std::make_shared<double> (-1.0);
        auto progress = [this, onProgress, lastReported] (double fraction)
        {
            if (onProgress == nullptr || fraction - *lastReported < 0.02)
                return;
            *lastReported = fraction;
            onMessageThread ([onProgress, fraction] { onProgress ((float) fraction); });
        };
        folder.createDirectory();
        juce::File file;
        HttpResult result;
        if (original)
        {
            const auto token = getAccessToken();
            const auto extension = sound.type.toLowerCase() == "aif" ? juce::String ("aiff") : sound.type.toLowerCase();
            file = folder.getChildFile (fileNameFor (sound, extension));
            result = downloadFile (juce::URL (apiBase + "/sounds/" + juce::String (sound.id) + "/download/"), file, *alive, "Authorization: Bearer " + token, progress);
        }
        if (! original || ! result.ok())
        {
            // The HQ MP3 preview (also if the original could not be downloaded)
            file = folder.getChildFile (fileNameFor (sound, "mp3"));
            *lastReported = -1.0;
            result = downloadFile (juce::URL (sound.previewURL), file, *alive, {}, progress);
        }
        juce::String error;
        if (! result.ok() || ! file.existsAsFile())
        {
            error = errorFor (result);
            file = juce::File();
        }
        onMessageThread ([callback, file, error] { callback (file, error); });
    });
}

//==============================================================================
juce::String FreesoundClient::startLogIn()
{
    login = FreesoundAuth::Login();
    return FreesoundAuth::getAuthorizeURL (FREESOUND_CLIENT_ID, login);
}

void FreesoundClient::logIn (const juce::String& pastedCode, std::function<void (juce::String)> callback)
{
    const auto code = FreesoundAuth::extractCode (pastedCode);
    if (code.isEmpty() || ! canLogIn())
    {
        callback (code.isEmpty() ? "No code" : "Logging in is not available in this build (no Freesound client ID)");
        return;
    }
    // A pasted URL carries the state: it must be the one of this login
    const auto state = FreesoundAuth::parameterIn (pastedCode, "state");
    if (state.isNotEmpty() && state != login.state)
    {
        callback ("The code is from another login: log in again");
        return;
    }
    pool.addJob ([this, code, callback, verifier = login.codeVerifier]
    {
        const auto response = FreesoundAuth::requestTokens (FREESOUND_CLIENT_ID, "authorization_code", code, verifier);
        const auto newTokens = FreesoundAuth::parseTokenResponse (response.json, juce::Time::currentTimeMillis());
        juce::String name;
        if (newTokens.isValid())
            name = FreesoundAuth::requestMe (newTokens.accessToken).json.getProperty ("username", {}).toString();
        const auto error = newTokens.isValid() ? juce::String() : response.getError();
        onMessageThread ([this, newTokens, name, error, callback]
        {
            if (newTokens.isValid())
            {
                {
                    const juce::ScopedLock lock (tokensLock);
                    tokens = newTokens;
                }
                username = name.isNotEmpty() ? name : juce::String ("(unknown user)");
                save();
            }
            callback (error);
        });
    });
}

void FreesoundClient::logOut()
{
    {
        const juce::ScopedLock lock (tokensLock);
        tokens = {};
    }
    username.clear();
    save();
}

juce::String FreesoundClient::getAccessToken()
{
    FreesoundAuth::Tokens current;
    {
        const juce::ScopedLock lock (tokensLock);
        current = tokens;
    }
    if (! current.needsRefresh (juce::Time::currentTimeMillis()))
        return current.accessToken;
    const auto response = FreesoundAuth::requestTokens (FREESOUND_CLIENT_ID, "refresh_token", current.refreshToken);
    const auto refreshed = FreesoundAuth::parseTokenResponse (response.json, juce::Time::currentTimeMillis());
    if (! refreshed.isValid())
        return current.accessToken;
    {
        const juce::ScopedLock lock (tokensLock);
        tokens = refreshed;
    }
    onMessageThread ([this] { save(); });
    return refreshed.accessToken;
}
