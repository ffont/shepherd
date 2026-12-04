/*
  ==============================================================================

    AudioFilePicker.mm

  ==============================================================================
*/

// Apple's headers first (JuceHeader.h's "using namespace juce" would make their Point ambiguous)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
 #import <UIKit/UIKit.h>
 #import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif

#include "AudioFilePicker.h"

#if JUCE_IOS

@interface ShepherdAudioPickerDelegate : NSObject <UIDocumentPickerDelegate>
{
@public
    std::function<void (const juce::File&)> callback;
}
@end

@implementation ShepherdAudioPickerDelegate
- (void) finish: (NSURL*) url
{
    auto done = std::move (callback);
    callback = nullptr;
    juce::File file;
    if (url != nil && url.path != nil)
        file = juce::File (juce::String::fromUTF8 ([url.path UTF8String]));
    if (done)
        done (file);
}
- (void) documentPicker: (UIDocumentPickerViewController*) controller didPickDocumentsAtURLs: (NSArray<NSURL*>*) urls
{
    juce::ignoreUnused (controller);
    [self finish: urls.firstObject];
}
- (void) documentPickerWasCancelled: (UIDocumentPickerViewController*) controller
{
    juce::ignoreUnused (controller);
    [self finish: nil];
}
@end

namespace
{
    ShepherdAudioPickerDelegate* pickerDelegate = nil;  // Kept while the app runs (the picker doesn't retain it)

    UIViewController* topViewController()
    {
        UIWindow* window = nil;
        for (UIScene* scene in [UIApplication sharedApplication].connectedScenes)
            if ([scene isKindOfClass: [UIWindowScene class]])
                for (UIWindow* w in ((UIWindowScene*) scene).windows)
                    if (w.isKeyWindow || window == nil)
                        window = w;
        UIViewController* controller = window.rootViewController;
        while (controller.presentedViewController != nil)
            controller = controller.presentedViewController;
        return controller;
    }
}

void AudioFilePicker::pick (std::function<void (const juce::File&)> callback)
{
    auto* presenter = topViewController();
    if (presenter == nil)
    {
        callback ({});
        return;
    }
    if (pickerDelegate == nil)
        pickerDelegate = [[ShepherdAudioPickerDelegate alloc] init];
    pickerDelegate->callback = std::move (callback);
    // A copy of the file (readable without security scoped access)
    auto* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes: @[ UTTypeAudio ] asCopy: YES];
    picker.delegate = pickerDelegate;
    picker.allowsMultipleSelection = NO;
    picker.modalPresentationStyle = UIModalPresentationFormSheet;
    [presenter presentViewController: picker animated: YES completion: nil];
   #if ! __has_feature(objc_arc)
    [picker release];
   #endif
}
#endif
