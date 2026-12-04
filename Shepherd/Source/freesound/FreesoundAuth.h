/*
  ==============================================================================

    FreesoundAuth.h

    Logging in to Freesound with OAuth2 (needed to download the original
    quality files of the sounds instead of their previews). The flow is the
    one Freesound offers to apps that can't receive a redirect: the user opens
    the authorization page in the browser, allows Shepherd, copies the code that
    Freesound shows and pastes it in Shepherd, which exchanges it for an access
    token (valid for 24 hours) and a refresh token (used to get new access
    tokens without logging in again).

    The OAuth client is the Freesound API application of Shepherd (a public
    client: its client ID, FREESOUND_CLIENT_ID, and no secret), with PKCE (S256)
    as Freesound requires: each login has a random code verifier, whose SHA-256
    (the code challenge) goes in the authorization URL, and the verifier itself
    in the code exchange, with a random state. The application's redirect URI
    must be Freesound's own "permission granted" page (redirectURI), which shows
    the code to the user.

    See https://freesound.org/docs/api/authentication.html

    The requests are blocking: call them from a background thread.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <random>

namespace FreesoundAuth
{
    inline const juce::String baseURL = "https://freesound.org/apiv2";

    inline const juce::String redirectURI = "https://freesound.org/home/app_permissions/permission_granted/";

    /** Base64url without padding (RFC 7636). */
    inline juce::String base64url (const void* data, size_t size)
    {
        return juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-').replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
    }

    /** 32 secure random bytes, base64url (43 characters): a code verifier or a state. */
    inline juce::String randomToken()
    {
        uint8_t bytes[32];
       #if JUCE_MAC || JUCE_IOS
        arc4random_buf (bytes, sizeof (bytes));
       #else
        std::random_device device;
        for (auto& byte : bytes)
            byte = (uint8_t) device();
       #endif
        return base64url (bytes, sizeof (bytes));
    }

    /** The S256 code challenge of a code verifier: base64url (SHA-256 (verifier)). */
    inline juce::String codeChallengeFor (const juce::String& codeVerifier)
    {
        const auto digest = juce::SHA256 (codeVerifier.toRawUTF8(), codeVerifier.getNumBytesAsUTF8()).getRawData();
        return base64url (digest.getData(), digest.getSize());
    }

    /** A login attempt: its code verifier and state (kept until the code is exchanged). */
    struct Login
    {
        juce::String codeVerifier = randomToken(), state = randomToken();
    };

    /** Page where the user allows Shepherd to access their account (opened in the browser). */
    inline juce::String getAuthorizeURL (const juce::String& clientID, const Login& login)
    {
        return baseURL + "/oauth2/authorize/?client_id=" + juce::URL::addEscapeChars (clientID, true)
             + "&response_type=code"
             + "&redirect_uri=" + juce::URL::addEscapeChars (redirectURI, true)
             + "&code_challenge=" + codeChallengeFor (login.codeVerifier)
             + "&code_challenge_method=S256"
             + "&state=" + login.state;
    }

    /** The value of a parameter in a pasted URL ("" if it has none). */
    inline juce::String parameterIn (const juce::String& text, const juce::String& name)
    {
        for (const auto& separator : { "?", "&" })
            if (text.contains (separator + name + "="))
                return juce::URL::removeEscapeChars (text.fromFirstOccurrenceOf (separator + name + "=", false, false)
                                                         .upToFirstOccurrenceOf ("&", false, false).trim());
        return {};
    }

    /** The authorization code from what the user pasted: the code itself, or the URL of the page that shows it. */
    inline juce::String extractCode (const juce::String& pasted)
    {
        auto text = pasted.trim();
        if (text.contains ("code="))
            text = text.fromFirstOccurrenceOf ("code=", false, false).upToFirstOccurrenceOf ("&", false, false);
        return text.removeCharacters (" \t\r\n\"'");
    }

    struct Tokens
    {
        juce::String accessToken, refreshToken;
        juce::int64 expiresAtMs = 0;  // Time (juce::Time::currentTimeMillis) when the access token expires

        bool isValid() const { return accessToken.isNotEmpty(); }
        /** The access token expires within the margin (it is refreshed in advance so downloads don't fail). */
        bool needsRefresh (juce::int64 nowMs, juce::int64 marginMs = 60 * 60 * 1000) const
        {
            return refreshToken.isNotEmpty() && nowMs >= expiresAtMs - marginMs;
        }
    };

    /** Tokens from the JSON answer of the token endpoint (empty if it has no access token). */
    inline Tokens parseTokenResponse (const juce::var& json, juce::int64 nowMs)
    {
        Tokens tokens;
        tokens.accessToken = json.getProperty ("access_token", {}).toString();
        tokens.refreshToken = json.getProperty ("refresh_token", {}).toString();
        const juce::int64 expiresIn = (juce::int64) json.getProperty ("expires_in", 86400);  // Seconds (24 hours by default)
        tokens.expiresAtMs = nowMs + expiresIn * 1000;
        if (tokens.accessToken.isEmpty())
            return {};
        return tokens;
    }

    struct Response
    {
        int status = 0;   // HTTP status (0 if the request failed)
        juce::var json;
        /** A message for the user when the request failed. */
        juce::String getError() const
        {
            if (status == 0)
                return "Could not connect to Freesound";
            const auto description = json.getProperty ("error_description", json.getProperty ("detail", json.getProperty ("error", {}))).toString();
            return "Freesound error " + juce::String (status) + (description.isNotEmpty() ? ": " + description : juce::String());
        }
    };

    inline Response request (juce::URL url, const juce::String& headers)
    {
        Response response;
        int status = 0;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (15000).withStatusCode (&status).withExtraHeaders (headers);
        if (auto stream = url.createInputStream (options))
        {
            response.json = juce::JSON::parse (stream->readEntireStreamAsString());
            response.status = status;
        }
        return response;
    }

    /** Exchanges an authorization code (grantType "authorization_code", with the login's code verifier) or a refresh
        token ("refresh_token") for new tokens. No client secret: Shepherd is a public client. */
    inline Response requestTokens (const juce::String& clientID, const juce::String& grantType, const juce::String& codeOrRefreshToken,
                                   const juce::String& codeVerifier = {})
    {
        juce::StringPairArray parameters;
        parameters.set ("client_id", clientID);
        parameters.set ("grant_type", grantType);
        if (grantType == "refresh_token")
            parameters.set ("refresh_token", codeOrRefreshToken);
        else
        {
            parameters.set ("code", codeOrRefreshToken);
            parameters.set ("redirect_uri", redirectURI);
            parameters.set ("code_verifier", codeVerifier);
        }
        juce::StringArray body;
        for (const auto& key : parameters.getAllKeys())
            body.add (key + "=" + juce::URL::addEscapeChars (parameters[key], true));
        const auto url = juce::URL (baseURL + "/oauth2/access_token/").withPOSTData (body.joinIntoString ("&"));
        return request (url, "Content-Type: application/x-www-form-urlencoded");
    }

    /** The user's profile ("username", ...). */
    inline Response requestMe (const juce::String& accessToken)
    {
        return request (juce::URL (baseURL + "/me/"), "Authorization: Bearer " + accessToken);
    }
}
