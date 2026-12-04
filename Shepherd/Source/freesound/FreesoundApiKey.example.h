/*
  ==============================================================================

    FreesoundApiKey.example.h

    Copy this file to FreesoundApiKey.h (in this folder, Source/freesound) and
    put the credentials of your Freesound API application in it
    (https://freesound.org/apiv2/apply/). FreesoundApiKey.h is not committed
    (see .gitignore). Without it, Shepherd builds without Freesound.

  ==============================================================================
*/

#pragma once

// The API key ("Client secret/Api key" of the application): searches and previews
#define FREESOUND_API_KEY ""

// The client ID of the same application, to log in to Freesound (to download the original files; OAuth2 with PKCE, no
// client secret). The application's redirect URI must be https://freesound.org/home/app_permissions/permission_granted/
// (Freesound then shows a code to paste in Shepherd). Leave it empty to build without login.
#define FREESOUND_CLIENT_ID ""
