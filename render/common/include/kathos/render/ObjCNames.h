//
//  ObjCNames.h
//  kathos-render
//
//  Objective-C classes share one namespace per process, and a host loads
//  several Kathos plugins (and sometimes several formats or versions of one)
//  side by side. Two bundles defining the same class name would make the
//  runtime pick one implementation for both. Every class here therefore gets
//  a per-plugin, per-version suffix (KATHOS_OBJC_SUFFIX, set by CMake), and the
//  render sources are compiled into each plugin separately.
//
//  Code uses the plain names below; the macros expand them.
//

#pragma once

#ifndef KATHOS_OBJC_SUFFIX
#error "KATHOS_OBJC_SUFFIX must be defined by the build"
#endif

#define KATHOS_OBJC_CAT2(a, b) a##_##b
#define KATHOS_OBJC_CAT(a, b) KATHOS_OBJC_CAT2(a, b)
#define KATHOS_OBJC_CLASS(name) KATHOS_OBJC_CAT(name, KATHOS_OBJC_SUFFIX)

#define KathosAnimatedView       KATHOS_OBJC_CLASS(KathosAnimatedView)
#define KathosDisplayLinkTarget  KATHOS_OBJC_CLASS(KathosDisplayLinkTarget)
#define KathosRightEdgeGroup     KATHOS_OBJC_CLASS(KathosRightEdgeGroup)
#define KathosScopeView          KATHOS_OBJC_CLASS(KathosScopeView)
#define KathosScopeBarsView      KATHOS_OBJC_CLASS(KathosScopeBarsView)
#define KathosSpectrumView       KATHOS_OBJC_CLASS(KathosSpectrumView)
#define KathosSpectrumTraceView  KATHOS_OBJC_CLASS(KathosSpectrumTraceView)
#define KathosSpectrumOverlayView KATHOS_OBJC_CLASS(KathosSpectrumOverlayView)
#define KathosMeterView          KATHOS_OBJC_CLASS(KathosMeterView)
#define KathosMeterLiveView      KATHOS_OBJC_CLASS(KathosMeterLiveView)
#define KathosSpectrogramView    KATHOS_OBJC_CLASS(KathosSpectrogramView)
#define KathosCompassView        KATHOS_OBJC_CLASS(KathosCompassView)
#define KathosCompassLiveView    KATHOS_OBJC_CLASS(KathosCompassLiveView)
#define KathosTunerView          KATHOS_OBJC_CLASS(KathosTunerView)
#define KathosTunerLiveView      KATHOS_OBJC_CLASS(KathosTunerLiveView)
#define KathosSpectrogramPlotView    KATHOS_OBJC_CLASS(KathosSpectrogramPlotView)
#define KathosSpectrogramOverlayView KATHOS_OBJC_CLASS(KathosSpectrogramOverlayView)
#define KathosSettingsPanel      KATHOS_OBJC_CLASS(KathosSettingsPanel)
#define KathosSettingsWindow     KATHOS_OBJC_CLASS(KathosSettingsWindow)
#define KathosSettingsWindowContent KATHOS_OBJC_CLASS(KathosSettingsWindowContent)
#define KathosFlippedView        KATHOS_OBJC_CLASS(KathosFlippedView)
#define KathosMenuItem           KATHOS_OBJC_CLASS(KathosMenuItem)
#define KathosEditorRootView     KATHOS_OBJC_CLASS(KathosEditorRootView)
#define KathosResizeGrip         KATHOS_OBJC_CLASS(KathosResizeGrip)
#define KathosLogoView           KATHOS_OBJC_CLASS(KathosLogoView)
#define KathosSuiteView          KATHOS_OBJC_CLASS(KathosSuiteView)
#define KathosSuitePane          KATHOS_OBJC_CLASS(KathosSuitePane)
#define KathosSuiteDivider       KATHOS_OBJC_CLASS(KathosSuiteDivider)
#define KathosSuiteHandle        KATHOS_OBJC_CLASS(KathosSuiteHandle)
