#pragma once

#include <windows.h>
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace piko {
namespace win_comp {

inline constexpr DWORD kWsExNoRedirectionBitmap = 0x00200000L;

using WinRtHStr = void*;
using WinRtBool = unsigned char;

struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };
struct Mat4x4 { float m[16]; };
struct UiColor { uint8_t a, r, g, b; };

// Verified Windows 10/11 WinRT & Composition Interop IIDs
inline constexpr GUID kIidIInspectable =
    {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
inline constexpr GUID kIidICompositor =
    {0xB403CA50, 0x7F8C, 0x4E83, {0x98, 0x5F, 0xCC, 0x45, 0x06, 0x00, 0x36, 0xD8}};
inline constexpr GUID kIidICompositor3 =
    {0xC9DD8EF0, 0x6EB1, 0x4E3C, {0xA6, 0x58, 0x67, 0x5D, 0x9C, 0x64, 0xD4, 0xAB}};
inline constexpr GUID kIidICompositor5 =
    {0x48EA31AD, 0x7FCD, 0x4076, {0xA7, 0x9C, 0x90, 0xCC, 0x4B, 0x85, 0x2C, 0x9B}};
inline constexpr GUID kIidICompositor6 =
    {0x7A38B2BD, 0xCEC8, 0x4EEB, {0x83, 0x0F, 0xD8, 0xD0, 0x7A, 0xED, 0xEB, 0xC3}};
inline constexpr GUID kIidICompositorInterop =
    {0x25297D5C, 0x3AD4, 0x4C9C, {0xB5, 0xCF, 0xE3, 0x6A, 0x38, 0x51, 0x23, 0x30}};
inline constexpr GUID kIidICompositorDesktopInterop =
    {0x29E691FA, 0x4567, 0x4DCA, {0xB3, 0x19, 0xD0, 0xF2, 0x07, 0xEB, 0x68, 0x07}};
inline constexpr GUID kIidICompositionTarget =
    {0xA1BEA8BA, 0xD726, 0x4663, {0x81, 0x29, 0x6B, 0x5E, 0x79, 0x27, 0xFF, 0xA6}};
inline constexpr GUID kIidIVisual =
    {0x117E202D, 0xA859, 0x4C89, {0x87, 0x3B, 0xC2, 0xAA, 0x56, 0x67, 0x88, 0xE3}};
inline constexpr GUID kIidICompositionBrush =
    {0xAB0D7608, 0x30C0, 0x40E9, {0xB5, 0x68, 0xB6, 0x0A, 0x6B, 0xD1, 0xFB, 0x46}};
inline constexpr GUID kIidICompositionClip =
    {0x1CCD2A52, 0xCFC7, 0x4ACE, {0x99, 0x83, 0x14, 0x6B, 0xB8, 0xEB, 0x6A, 0x3C}};
inline constexpr GUID kIidICompositionGeometry =
    {0xE985217C, 0x6A17, 0x4207, {0xAB, 0xD8, 0x5F, 0xD3, 0xDD, 0x61, 0x2A, 0x9D}};
inline constexpr GUID kIidICompositionEffectSourceParameterFactory =
    {0xB3D9F276, 0xABA3, 0x4724, {0xAC, 0xF3, 0xD0, 0x39, 0x74, 0x64, 0xDB, 0x1C}};
inline constexpr GUID kIidIGraphicsEffect =
    {0xCB51C0CE, 0x8FE6, 0x4636, {0xB2, 0x02, 0x86, 0x1F, 0xAA, 0x07, 0xD8, 0xF3}};
inline constexpr GUID kIidIGraphicsEffectSource =
    {0x2D8F9DDC, 0x4339, 0x4EB9, {0x92, 0x16, 0xF9, 0xDE, 0xB7, 0x56, 0x58, 0xA2}};
inline constexpr GUID kIidIGraphicsEffectD2D1Interop =
    {0x2FC57384, 0xA068, 0x44D7, {0xA3, 0x31, 0x30, 0x98, 0x2F, 0xCF, 0x71, 0x77}};
inline constexpr GUID kIidIPropertyValue =
    {0x4BD682DD, 0x7554, 0x40E9, {0x9A, 0x9B, 0x82, 0x65, 0x4E, 0xDE, 0x7E, 0x62}};
inline constexpr GUID kIidIPropertyValueStatics =
    {0x629BDBC8, 0xD932, 0x4FF4, {0x96, 0xB9, 0x8D, 0x96, 0xC5, 0xC1, 0xE8, 0x58}};
inline constexpr GUID kClsidD2D1GaussianBlur =
    {0x1FEB6D69, 0x2FE6, 0x4AC9, {0x8C, 0x58, 0x1D, 0x7F, 0x93, 0xE7, 0xA6, 0xA5}};

struct IInspectableAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetIids(ULONG* iid_count, GUID** iids) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRuntimeClassName(WinRtHStr* class_name) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTrustLevel(int32_t* trust_level) = 0;
};

struct IPropertyValueAbi : public IInspectableAbi {};
struct IGraphicsEffectSourceAbi : public IInspectableAbi {};
struct IGraphicsEffectAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Name(WinRtHStr* name) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Name(WinRtHStr name) = 0;
};

struct ICompositionBrushAbi : public IInspectableAbi {};
struct ICompositionClipAbi : public IInspectableAbi {};
struct ICompositionSurfaceAbi : public IInspectableAbi {};
struct ICompositionGeometryAbi : public IInspectableAbi {};
struct IDesktopWindowTargetAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_IsTopmost(WinRtBool* value) = 0;
};

struct IVisualAbi;
struct IContainerVisualAbi;

struct ICompositionTargetAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Root(IVisualAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Root(IVisualAbi* value) = 0;
};

struct IVisualCollectionAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Count(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAbove(IVisualAbi* newChild, IVisualAbi* sibling) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAtBottom(IVisualAbi* newChild) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAtTop(IVisualAbi* newChild) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertBelow(IVisualAbi* newChild, IVisualAbi* sibling) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(IVisualAbi* child) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveAll() = 0;
};

struct IContainerVisualAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Children(IVisualCollectionAbi** value) = 0;
};

struct ISpriteVisualAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Brush(ICompositionBrushAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Brush(ICompositionBrushAbi* value) = 0;
};

struct IVisualAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_AnchorPoint(Vec2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AnchorPoint(Vec2 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackfaceVisibility(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackfaceVisibility(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderMode(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderMode(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CenterPoint(Vec3* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CenterPoint(Vec3 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Clip(ICompositionClipAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Clip(ICompositionClipAbi* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CompositeMode(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CompositeMode(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(WinRtBool* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(WinRtBool value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Offset(Vec3* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Offset(Vec3 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(FLOAT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Orientation(Quat* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Orientation(Quat value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Parent(IContainerVisualAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngle(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngle(FLOAT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngleInDegrees(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngleInDegrees(FLOAT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAxis(Vec3* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAxis(Vec3 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Scale(Vec3* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Scale(Vec3 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Vec2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Size(Vec2 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TransformMatrix(Mat4x4* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TransformMatrix(Mat4x4 value) = 0;
};

struct ICompositionEffectBrushAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE GetSourceParameter(WinRtHStr name, ICompositionBrushAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSourceParameter(WinRtHStr name, ICompositionBrushAbi* source) = 0;
};

struct ICompositionEffectFactoryAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE CreateBrush(ICompositionEffectBrushAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ExtendedError(HRESULT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_LoadStatus(int32_t* value) = 0;
};

struct ICompositionSurfaceBrushAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_BitmapInterpolationMode(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BitmapInterpolationMode(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignmentRatio(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignmentRatio(FLOAT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Stretch(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Stretch(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Surface(ICompositionSurfaceAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Surface(ICompositionSurfaceAbi* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VerticalAlignmentRatio(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_VerticalAlignmentRatio(FLOAT value) = 0;
};

struct ICompositionRoundedRectangleGeometryAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_CornerRadius(Vec2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CornerRadius(Vec2 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Offset(Vec2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Offset(Vec2 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Vec2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Size(Vec2 value) = 0;
};

struct ICompositionGeometricClipAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Geometry(ICompositionGeometryAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Geometry(ICompositionGeometryAbi* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ViewBox(IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ViewBox(IInspectableAbi* value) = 0;
};

struct ICompositorAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE CreateColorKeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrush(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrushWithColor(UiColor color, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerVisual(IContainerVisualAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCubicBezierEasingFunction(Vec2 p1, Vec2 p2, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactory(IGraphicsEffectAbi* fx, ICompositionEffectFactoryAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactoryWithProperties(IGraphicsEffectAbi* fx, IInspectableAbi* anim, ICompositionEffectFactoryAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimationWithExpression(WinRtHStr expr, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClip(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClipWithInsets(FLOAT l, FLOAT t, FLOAT r, FLOAT b, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateLinearEasingFunction(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePropertySet(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateQuaternionKeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScalarKeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScopedBatch(int32_t batchType, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpriteVisual(ISpriteVisualAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSurfaceBrush(ICompositionSurfaceBrushAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSurfaceBrushWithSurface(ICompositionSurfaceAbi* surface, ICompositionSurfaceBrushAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateTargetForCurrentView(ICompositionTargetAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateVector2KeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateVector3KeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateVector4KeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCommitBatch(int32_t batchType, IInspectableAbi** result) = 0;
};

struct ICompositor3Abi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE CreateHostBackdropBrush(IInspectableAbi** result) = 0;
};

struct ICompositor5Abi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Comment(WinRtHStr* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Comment(WinRtHStr value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_GlobalPlaybackRate(FLOAT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_GlobalPlaybackRate(FLOAT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBounceScalarAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBounceVector2Animation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBounceVector3Animation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerShape(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEllipseGeometry(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateLineGeometry(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePathGeometry(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePathGeometryWithPath(IInspectableAbi* path, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePathKeyFrameAnimation(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateRectangleGeometry(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateRoundedRectangleGeometry(ICompositionRoundedRectangleGeometryAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateShapeVisual(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpriteShape(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpriteShapeWithGeometry(ICompositionGeometryAbi* geometry, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateViewBox(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE RequestCommitAsync(IInspectableAbi** result) = 0;
};

struct ICompositor6Abi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE CreateGeometricClip(ICompositionGeometricClipAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateGeometricClipWithGeometry(ICompositionGeometryAbi* geometry, ICompositionGeometricClipAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateRedirectVisual(IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateRedirectVisualWithSource(IVisualAbi* source, IInspectableAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBooleanKeyFrameAnimation(IInspectableAbi** result) = 0;
};

struct ICompositorInteropAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateCompositionSurfaceForHandle(HANDLE swapchain, ICompositionSurfaceAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCompositionSurfaceForSwapChain(IUnknown* swapchain, ICompositionSurfaceAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateGraphicsDevice(IUnknown* device, IInspectableAbi** result) = 0;
};

struct ICompositorDesktopInteropAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateDesktopWindowTarget(HWND hwndTarget, BOOL isTopmost, IDesktopWindowTargetAbi** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnsureOnThread(DWORD threadId) = 0;
};

struct ICompositionEffectSourceParameterFactoryAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE Create(WinRtHStr name, IInspectableAbi** result) = 0;
};

struct IPropertyValueStaticsAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE CreateEmpty(IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateUInt8(uint8_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInt16(int16_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateUInt16(uint16_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInt32(int32_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateUInt32(uint32_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInt64(int64_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateUInt64(uint64_t v, IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSingle(float v, IInspectableAbi** value) = 0;
};

enum PikoGraphicsEffectPropertyMapping {
    PikoMappingUnknown = 0,
    PikoMappingDirect = 1
};

struct IGraphicsEffectD2D1InteropAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name,
        UINT* index,
        PikoGraphicsEffectPropertyMapping* mapping) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProperty(UINT index, IPropertyValueAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSource(UINT index, IGraphicsEffectSourceAbi** source) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) = 0;
};

struct PikoDispatcherQueueOptions {
    DWORD dwSize;
    int32_t threadType;    // 2 = DQTYPE_THREAD_CURRENT
    int32_t apartmentType; // 0 = DQTAT_COM_NONE
};

struct WinRtCompLoader {
    using FnRoActivate = HRESULT(WINAPI*)(WinRtHStr, IInspectableAbi**);
    using FnRoGetFactory = HRESULT(WINAPI*)(WinRtHStr, REFIID, void**);
    using FnWinCreateStr = HRESULT(WINAPI*)(LPCWSTR, UINT32, WinRtHStr*);
    using FnWinDeleteStr = HRESULT(WINAPI*)(WinRtHStr);
    using FnWinDupStr = HRESULT(WINAPI*)(WinRtHStr, WinRtHStr*);
    using FnCreateDQ = HRESULT(WINAPI*)(PikoDispatcherQueueOptions, IUnknown**);
    using FnDwmSetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);

    HMODULE combase = nullptr;
    HMODULE coremsg = nullptr;
    HMODULE dwmapi = nullptr;
    FnRoActivate ro_activate = nullptr;
    FnRoGetFactory ro_get_factory = nullptr;
    FnWinCreateStr create_str = nullptr;
    FnWinDeleteStr delete_str = nullptr;
    FnWinDupStr dup_str = nullptr;
    FnCreateDQ create_dq = nullptr;
    FnDwmSetAttr dwm_set_attr = nullptr;
    bool ok = false;

    WinRtCompLoader() {
        combase = LoadLibraryW(L"combase.dll");
        coremsg = LoadLibraryW(L"CoreMessaging.dll");
        dwmapi = LoadLibraryW(L"dwmapi.dll");
        if (combase) {
            ro_activate = reinterpret_cast<FnRoActivate>(reinterpret_cast<void*>(GetProcAddress(combase, "RoActivateInstance")));
            ro_get_factory = reinterpret_cast<FnRoGetFactory>(reinterpret_cast<void*>(GetProcAddress(combase, "RoGetActivationFactory")));
            create_str = reinterpret_cast<FnWinCreateStr>(reinterpret_cast<void*>(GetProcAddress(combase, "WindowsCreateString")));
            delete_str = reinterpret_cast<FnWinDeleteStr>(reinterpret_cast<void*>(GetProcAddress(combase, "WindowsDeleteString")));
            dup_str = reinterpret_cast<FnWinDupStr>(reinterpret_cast<void*>(GetProcAddress(combase, "WindowsDuplicateString")));
        }
        if (coremsg) {
            create_dq = reinterpret_cast<FnCreateDQ>(reinterpret_cast<void*>(GetProcAddress(coremsg, "CreateDispatcherQueueController")));
        }
        if (dwmapi) {
            dwm_set_attr = reinterpret_cast<FnDwmSetAttr>(reinterpret_cast<void*>(GetProcAddress(dwmapi, "DwmSetWindowAttribute")));
        }
        ok = (ro_activate && ro_get_factory && create_str && delete_str && dup_str && create_dq && dwm_set_attr);
    }
};

inline const WinRtCompLoader& comp_api() {
    static WinRtCompLoader api;
    return api;
}

struct ScopedHStr {
    WinRtHStr h = nullptr;
    ScopedHStr() = default;
    explicit ScopedHStr(const wchar_t* s) {
        if (s && comp_api().create_str) {
            comp_api().create_str(s, static_cast<UINT32>(wcslen(s)), &h);
        }
    }
    ~ScopedHStr() {
        if (h && comp_api().delete_str) comp_api().delete_str(h);
    }
    ScopedHStr(const ScopedHStr&) = delete;
    ScopedHStr& operator=(const ScopedHStr&) = delete;
};

// Lightweight custom D2D1 GaussianBlurEffect bridge for Windows.UI.Composition (zero Win2D dependency)
class GaussianBlurEffect final
    : public IGraphicsEffectAbi,
      public IGraphicsEffectSourceAbi,
      public IGraphicsEffectD2D1InteropAbi {
public:
    GaussianBlurEffect(float sigma, IGraphicsEffectSourceAbi* src, IPropertyValueStaticsAbi* pv_statics)
        : ref_(1), sigma_(sigma), src_(src), pv_statics_(pv_statics) {
        if (src_) src_->AddRef();
        if (pv_statics_) pv_statics_->AddRef();
        if (comp_api().create_str) {
            comp_api().create_str(L"PikoBlur", 8, &name_);
        }
    }

    ~GaussianBlurEffect() {
        if (name_ && comp_api().delete_str) comp_api().delete_str(name_);
        if (src_) src_->Release();
        if (pv_statics_) pv_statics_->Release();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIidIInspectable) || IsEqualIID(riid, kIidIGraphicsEffect)) {
            *ppv = static_cast<IGraphicsEffectAbi*>(this);
        } else if (IsEqualIID(riid, kIidIGraphicsEffectSource)) {
            *ppv = static_cast<IGraphicsEffectSourceAbi*>(this);
        } else if (IsEqualIID(riid, kIidIGraphicsEffectD2D1Interop)) {
            *ppv = static_cast<IGraphicsEffectD2D1InteropAbi*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(ref_.fetch_add(1) + 1);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG n = static_cast<ULONG>(ref_.fetch_sub(1) - 1);
        if (n == 0) delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE GetIids(ULONG* iidCount, GUID** iids) override {
        if (!iidCount || !iids) return E_INVALIDARG;
        *iidCount = 0;
        *iids = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(WinRtHStr* className) override {
        if (!className) return E_INVALIDARG;
        if (comp_api().create_str) return comp_api().create_str(L"Piko.GaussianBlurEffect", 23, className);
        *className = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetTrustLevel(int32_t* trustLevel) override {
        if (!trustLevel) return E_INVALIDARG;
        *trustLevel = 0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Name(WinRtHStr* name) override {
        if (!name) return E_INVALIDARG;
        if (name_ && comp_api().dup_str) return comp_api().dup_str(name_, name);
        *name = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE put_Name(WinRtHStr name) override {
        if (name_ && comp_api().delete_str) {
            comp_api().delete_str(name_);
            name_ = nullptr;
        }
        if (name && comp_api().dup_str) return comp_api().dup_str(name, &name_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) override {
        if (!id) return E_INVALIDARG;
        *id = kClsidD2D1GaussianBlur;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name,
        UINT* index,
        PikoGraphicsEffectPropertyMapping* mapping) override {
        if (!name || !index || !mapping) return E_INVALIDARG;
        if (wcscmp(name, L"BlurAmount") == 0) {
            *index = D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION;
            *mapping = PikoMappingDirect;
            return S_OK;
        }
        if (wcscmp(name, L"Optimization") == 0) {
            *index = D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION;
            *mapping = PikoMappingDirect;
            return S_OK;
        }
        if (wcscmp(name, L"BorderMode") == 0) {
            *index = D2D1_GAUSSIANBLUR_PROP_BORDER_MODE;
            *mapping = PikoMappingDirect;
            return S_OK;
        }
        return E_INVALIDARG;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) override {
        if (!count) return E_INVALIDARG;
        *count = 3;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetProperty(UINT index, IPropertyValueAbi** value) override {
        if (!value || !pv_statics_) return E_INVALIDARG;
        *value = nullptr;
        IInspectableAbi* boxed = nullptr;
        HRESULT hr = E_INVALIDARG;
        if (index == D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION) {
            hr = pv_statics_->CreateSingle(sigma_, &boxed);
        } else if (index == D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION) {
            hr = pv_statics_->CreateUInt32(1u /* BALANCED */, &boxed);
        } else if (index == D2D1_GAUSSIANBLUR_PROP_BORDER_MODE) {
            hr = pv_statics_->CreateUInt32(static_cast<UINT32>(D2D1_BORDER_MODE_HARD), &boxed);
        }
        if (FAILED(hr) || !boxed) return hr;
        hr = boxed->QueryInterface(kIidIPropertyValue, reinterpret_cast<void**>(value));
        boxed->Release();
        return hr;
    }

    HRESULT STDMETHODCALLTYPE GetSource(UINT index, IGraphicsEffectSourceAbi** source) override {
        if (!source || index != 0) return E_INVALIDARG;
        *source = src_;
        if (*source) (*source)->AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) override {
        if (!count) return E_INVALIDARG;
        *count = 1;
        return S_OK;
    }

private:
    std::atomic<LONG> ref_;
    float sigma_ = 6.0f;
    WinRtHStr name_ = nullptr;
    IGraphicsEffectSourceAbi* src_ = nullptr;
    IPropertyValueStaticsAbi* pv_statics_ = nullptr;
};

struct BlurSlot {
    ISpriteVisualAbi* sprite = nullptr;
    IVisualAbi* visual = nullptr;
    ICompositionRoundedRectangleGeometryAbi* rrect = nullptr;
    ICompositionGeometricClipAbi* clip = nullptr;
    bool using_compact_brush = false;

    void release() {
        if (clip) { clip->Release(); clip = nullptr; }
        if (rrect) { rrect->Release(); rrect = nullptr; }
        if (visual) { visual->Release(); visual = nullptr; }
        if (sprite) { sprite->Release(); sprite = nullptr; }
    }
};

class WinLiveGlassCompositor {
public:
    WinLiveGlassCompositor() = default;
    ~WinLiveGlassCompositor() { shutdown(); }

    const char* last_error_stage() const { return fail_stage_; }
    HRESULT last_hr() const { return fail_hr_; }

    bool init(HWND hwnd, ID2D1Factory1* d2d_factory, float dpi_scale = 1.0f) {
        shutdown();
        fail_stage_ = "none";
        fail_hr_ = S_OK;
        if (!hwnd || !d2d_factory || !comp_api().ok) {
            fail_stage_ = "api_load";
            return false;
        }
        hwnd_ = hwnd;
        d2d_factory_ = d2d_factory;
        float sc = std::max(0.75f, std::min(3.0f, dpi_scale));

        // 1. Enable DWM Host Backdrop Brush sampling for this Win32 HWND
        BOOL allow_backdrop = TRUE;
        comp_api().dwm_set_attr(hwnd_, 17 /* DWMWA_USE_HOSTBACKDROPBRUSH */, &allow_backdrop, sizeof(allow_backdrop));

        // 2. Create DispatcherQueue on current UI thread (required by Windows.UI.Composition.Compositor)
        PikoDispatcherQueueOptions dq_opts {sizeof(PikoDispatcherQueueOptions), 2 /* CURRENT */, 0 /* NONE */};
        HRESULT hr = comp_api().create_dq(dq_opts, &dq_ctrl_);
        if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
            return fail("dispatcher_queue", hr);
        }

        // 3. Create D3D11 Hardware Device (with WARP fallback) + Direct2D 1.1 DeviceContext
        D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
        };
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, 4, D3D11_SDK_VERSION, &d3d_device_, nullptr, &d3d_ctx_);
        if (FAILED(hr) || !d3d_device_) {
            hr = D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                levels, 4, D3D11_SDK_VERSION, &d3d_device_, nullptr, &d3d_ctx_);
            if (FAILED(hr) || !d3d_device_) return fail("d3d11_device", hr);
        }

        IDXGIDevice* dxgi_dev = nullptr;
        hr = d3d_device_->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi_dev));
        if (FAILED(hr) || !dxgi_dev) return fail("dxgi_device", hr);

        hr = d2d_factory_->CreateDevice(dxgi_dev, &d2d_device_);
        if (SUCCEEDED(hr) && d2d_device_) {
            hr = d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_ctx_);
        }

        IDXGIAdapter* adapter = nullptr;
        if (SUCCEEDED(hr)) hr = dxgi_dev->GetAdapter(&adapter);
        if (SUCCEEDED(hr) && adapter) {
            hr = adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&dxgi_factory_));
        }
        if (adapter) adapter->Release();
        dxgi_dev->Release();
        if (FAILED(hr) || !d2d_ctx_ || !dxgi_factory_) return fail("d2d_dxgi_factory", hr);

        // 4. Activate Windows.UI.Composition.Compositor
        IInspectableAbi* comp_insp = nullptr;
        {
            ScopedHStr cls(L"Windows.UI.Composition.Compositor");
            hr = comp_api().ro_activate(cls.h, &comp_insp);
        }
        if (FAILED(hr) || !comp_insp) return fail("activate_compositor", hr);

        hr = comp_insp->QueryInterface(kIidICompositor, reinterpret_cast<void**>(&compositor_));
        comp_insp->Release();
        if (FAILED(hr) || !compositor_) return fail("qi_compositor", hr);

        // 5. Attach DesktopWindowTarget to our HWND
        ICompositorDesktopInteropAbi* desk_interop = nullptr;
        hr = compositor_->QueryInterface(kIidICompositorDesktopInterop, reinterpret_cast<void**>(&desk_interop));
        if (FAILED(hr) || !desk_interop) return fail("qi_desktop_interop", hr);

        hr = desk_interop->CreateDesktopWindowTarget(hwnd_, TRUE, &desktop_target_);
        desk_interop->Release();
        if (FAILED(hr) || !desktop_target_) return fail("create_desktop_target", hr);

        ICompositionTargetAbi* comp_target = nullptr;
        hr = desktop_target_->QueryInterface(kIidICompositionTarget, reinterpret_cast<void**>(&comp_target));
        if (FAILED(hr) || !comp_target) return fail("qi_comp_target", hr);

        // 6. Create Root ContainerVisual
        hr = compositor_->CreateContainerVisual(&root_container_);
        if (SUCCEEDED(hr) && root_container_) {
            hr = root_container_->QueryInterface(kIidIVisual, reinterpret_cast<void**>(&root_vis_));
        }
        if (SUCCEEDED(hr) && root_vis_) {
            hr = comp_target->put_Root(root_vis_);
        }
        comp_target->Release();
        if (FAILED(hr) || !root_container_ || !root_vis_) return fail("create_root", hr);

        // 7. Create Live GPU HostBackdropBrush + Gaussian Blur Brushes (Expanded 6.2 & Compact 2.6)
        ICompositor3Abi* comp3 = nullptr;
        hr = compositor_->QueryInterface(kIidICompositor3, reinterpret_cast<void**>(&comp3));
        if (FAILED(hr) || !comp3) return fail("qi_compositor3", hr);
        hr = comp3->CreateHostBackdropBrush(&host_backdrop_);
        comp3->Release();
        if (FAILED(hr) || !host_backdrop_) return fail("create_host_backdrop", hr);

        ICompositionBrushAbi* host_base_brush = nullptr;
        hr = host_backdrop_->QueryInterface(kIidICompositionBrush, reinterpret_cast<void**>(&host_base_brush));
        if (FAILED(hr) || !host_base_brush) return fail("qi_host_brush", hr);

        blur_brush_expanded_ = create_blur_brush(4.2f * sc, host_base_brush);
        if (!blur_brush_expanded_) { host_base_brush->Release(); const char* st = fail_stage_; HRESULT eh = fail_hr_; shutdown(); fail_stage_ = st; fail_hr_ = eh; return false; }
        blur_brush_compact_ = create_blur_brush(1.9f * sc, host_base_brush);
        host_base_brush->Release();
        if (!blur_brush_compact_) { const char* st = fail_stage_; HRESULT eh = fail_hr_; shutdown(); fail_stage_ = st; fail_hr_ = eh; return false; }

        // 8. Create 5 GPU-clipped backdrop SpriteVisuals (Main pill + up to 4 detached circles/pills for Split & Spotlight)
        IVisualCollectionAbi* children = nullptr;
        hr = root_container_->get_Children(&children);
        if (FAILED(hr) || !children) return fail("get_children", hr);

        for (int i = 0; i < kMaxBlurSlots; ++i) {
            if (!create_blur_slot(slots_[i], children)) {
                children->Release();
                return fail("create_blur_slot", E_FAIL);
            }
        }

        // 9. Create Foreground Direct2D SwapChain Visual layered ON TOP of live blurred backdrop
        hr = compositor_->CreateSpriteVisual(&ui_sprite_);
        if (SUCCEEDED(hr) && ui_sprite_) {
            hr = ui_sprite_->QueryInterface(kIidIVisual, reinterpret_cast<void**>(&ui_vis_));
        }
        if (SUCCEEDED(hr) && ui_vis_) {
            hr = children->InsertAtTop(ui_vis_);
        }
        children->Release();
        if (FAILED(hr) || !ui_sprite_ || !ui_vis_) return fail("create_ui_visual", hr);

        if (!ensure_swap_chain(260, 80)) return fail("create_swap_chain", E_FAIL);

        initialized_ = true;
        return true;
    }

    void shutdown() {
        initialized_ = false;
        if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);
        if (d2d_target_bmp_) { d2d_target_bmp_->Release(); d2d_target_bmp_ = nullptr; }
        if (ui_brush_) { ui_brush_->Release(); ui_brush_ = nullptr; }
        if (ui_surface_) { ui_surface_->Release(); ui_surface_ = nullptr; }
        if (swap_chain_) { swap_chain_->Release(); swap_chain_ = nullptr; }
        if (ui_vis_) { ui_vis_->Release(); ui_vis_ = nullptr; }
        if (ui_sprite_) { ui_sprite_->Release(); ui_sprite_ = nullptr; }
        for (int i = kMaxBlurSlots - 1; i >= 0; --i) slots_[i].release();
        if (blur_brush_compact_) { blur_brush_compact_->Release(); blur_brush_compact_ = nullptr; }
        if (blur_brush_expanded_) { blur_brush_expanded_->Release(); blur_brush_expanded_ = nullptr; }
        if (host_backdrop_) { host_backdrop_->Release(); host_backdrop_ = nullptr; }
        if (root_vis_) { root_vis_->Release(); root_vis_ = nullptr; }
        if (root_container_) { root_container_->Release(); root_container_ = nullptr; }
        if (desktop_target_) { desktop_target_->Release(); desktop_target_ = nullptr; }
        if (compositor_) { compositor_->Release(); compositor_ = nullptr; }
        if (dxgi_factory_) { dxgi_factory_->Release(); dxgi_factory_ = nullptr; }
        if (d2d_ctx_) { d2d_ctx_->Release(); d2d_ctx_ = nullptr; }
        if (d2d_device_) { d2d_device_->Release(); d2d_device_ = nullptr; }
        if (d3d_ctx_) { d3d_ctx_->Release(); d3d_ctx_ = nullptr; }
        if (d3d_device_) { d3d_device_->Release(); d3d_device_ = nullptr; }
        if (dq_ctrl_) { dq_ctrl_->Release(); dq_ctrl_ = nullptr; }
        sc_w_ = 0;
        sc_h_ = 0;
        hwnd_ = nullptr;
    }

    bool ready() const { return initialized_; }
    ID2D1DeviceContext* d2d_context() const { return d2d_ctx_; }

    bool resize_if_needed(int px_w, int px_h) {
        if (!initialized_) return false;
        px_w = std::max(1, px_w);
        px_h = std::max(1, px_h);
        if (px_w == sc_w_ && px_h == sc_h_ && swap_chain_ && d2d_target_bmp_) {
            return true;
        }
        return ensure_swap_chain(px_w, px_h);
    }

    void set_root_opacity(float opacity) {
        if (!initialized_ || !root_vis_) return;
        float op = std::max(0.0f, std::min(1.0f, opacity));
        root_vis_->put_Opacity(op);
    }

    void set_backdrop_hidden() {
        if (!initialized_) return;
        for (int i = 0; i < kMaxBlurSlots; ++i) {
            if (slots_[i].visual) slots_[i].visual->put_IsVisible(0);
        }
    }

    void set_backdrop_slot(
        int slot_index,
        bool visible,
        float x_px,
        float y_px,
        float w_px,
        float h_px,
        float r_px,
        bool flat_top,
        bool compact_blur,
        float opacity = 1.0f) {
        if (!initialized_ || slot_index < 0 || slot_index >= kMaxBlurSlots) return;
        BlurSlot& sl = slots_[slot_index];
        if (!sl.visual || !sl.rrect || !sl.sprite) return;
        float op = std::max(0.0f, std::min(1.0f, opacity));
        if (!visible || w_px < 1.0f || h_px < 1.0f || op <= 0.005f) {
            sl.visual->put_IsVisible(0);
            return;
        }
        if (sl.using_compact_brush != compact_blur) {
            sl.sprite->put_Brush(compact_blur ? blur_brush_compact_ : blur_brush_expanded_);
            sl.using_compact_brush = compact_blur;
        }
        float rad = std::max(0.0f, std::min(r_px, std::min(w_px, h_px) * 0.5f));
        sl.visual->put_Opacity(op);
        sl.visual->put_Offset({x_px, y_px, 0.0f});
        sl.visual->put_Size({w_px, h_px});
        if (flat_top && rad > 0.5f) {
            sl.rrect->put_Offset({0.0f, -rad});
            sl.rrect->put_Size({w_px, h_px + rad});
        } else {
            sl.rrect->put_Offset({0.0f, 0.0f});
            sl.rrect->put_Size({w_px, h_px});
        }
        sl.rrect->put_CornerRadius({rad, rad});
        sl.visual->put_IsVisible(1);
    }

    void present() {
        if (!initialized_ || !swap_chain_) return;
        swap_chain_->Present(0, 0);
    }

private:
    bool fail(const char* stage, HRESULT hr) {
        fail_stage_ = stage;
        fail_hr_ = hr;
        shutdown();
        return false;
    }

    ICompositionBrushAbi* create_blur_brush(float sigma, ICompositionBrushAbi* host_base_brush) {
        IPropertyValueStaticsAbi* pv_statics = nullptr;
        {
            ScopedHStr pv_cls(L"Windows.Foundation.PropertyValue");
            HRESULT hr0 = comp_api().ro_get_factory(pv_cls.h, kIidIPropertyValueStatics, reinterpret_cast<void**>(&pv_statics));
            if (FAILED(hr0) || !pv_statics) { fail_stage_ = "blur_pv_factory"; fail_hr_ = hr0; return nullptr; }
        }

        ICompositionEffectSourceParameterFactoryAbi* sp_factory = nullptr;
        {
            ScopedHStr sp_cls(L"Windows.UI.Composition.CompositionEffectSourceParameter");
            HRESULT hr0 = comp_api().ro_get_factory(sp_cls.h, kIidICompositionEffectSourceParameterFactory, reinterpret_cast<void**>(&sp_factory));
            if (FAILED(hr0) || !sp_factory) { pv_statics->Release(); fail_stage_ = "blur_sp_factory"; fail_hr_ = hr0; return nullptr; }
        }

        IInspectableAbi* sp = nullptr;
        ScopedHStr src_name(L"source");
        HRESULT hr = sp_factory->Create(src_name.h, &sp);
        sp_factory->Release();
        if (FAILED(hr) || !sp) {
            pv_statics->Release();
            fail_stage_ = "blur_sp_create"; fail_hr_ = hr;
            return nullptr;
        }

        IGraphicsEffectSourceAbi* src_iface = nullptr;
        hr = sp->QueryInterface(kIidIGraphicsEffectSource, reinterpret_cast<void**>(&src_iface));
        sp->Release();
        if (FAILED(hr) || !src_iface) {
            pv_statics->Release();
            fail_stage_ = "blur_sp_qi"; fail_hr_ = hr;
            return nullptr;
        }

        auto* blur_fx = new GaussianBlurEffect(sigma, src_iface, pv_statics);
        src_iface->Release();
        pv_statics->Release();

        ICompositionEffectFactoryAbi* fx_factory = nullptr;
        hr = compositor_->CreateEffectFactory(static_cast<IGraphicsEffectAbi*>(blur_fx), &fx_factory);
        blur_fx->Release();
        if (FAILED(hr) || !fx_factory) { fail_stage_ = "blur_fx_factory"; fail_hr_ = hr; return nullptr; }

        int32_t load_status = -1;
        HRESULT ext_err = S_OK;
        fx_factory->get_LoadStatus(&load_status);
        fx_factory->get_ExtendedError(&ext_err);
        if ((load_status != 0 /* Success */ && load_status != 2 /* Pending */) || FAILED(ext_err)) {
            fx_factory->Release();
            fail_stage_ = "blur_load_status";
            fail_hr_ = FAILED(ext_err) ? ext_err : static_cast<HRESULT>(load_status);
            return nullptr;
        }

        ICompositionEffectBrushAbi* fx_brush = nullptr;
        hr = fx_factory->CreateBrush(&fx_brush);
        fx_factory->Release();
        if (FAILED(hr) || !fx_brush) { fail_stage_ = "blur_create_brush"; fail_hr_ = hr; return nullptr; }

        hr = fx_brush->SetSourceParameter(src_name.h, host_base_brush);
        if (FAILED(hr)) {
            fx_brush->Release();
            fail_stage_ = "blur_set_src"; fail_hr_ = hr;
            return nullptr;
        }

        ICompositionBrushAbi* out_brush = nullptr;
        hr = fx_brush->QueryInterface(kIidICompositionBrush, reinterpret_cast<void**>(&out_brush));
        fx_brush->Release();
        if (FAILED(hr)) { fail_stage_ = "blur_qi_out"; fail_hr_ = hr; return nullptr; }
        return out_brush;
    }

    bool create_blur_slot(BlurSlot& sl, IVisualCollectionAbi* children) {
        HRESULT hr = compositor_->CreateSpriteVisual(&sl.sprite);
        if (FAILED(hr) || !sl.sprite) return false;
        hr = sl.sprite->QueryInterface(kIidIVisual, reinterpret_cast<void**>(&sl.visual));
        if (FAILED(hr) || !sl.visual) return false;

        ICompositor5Abi* comp5 = nullptr;
        ICompositor6Abi* comp6 = nullptr;
        if (FAILED(compositor_->QueryInterface(kIidICompositor5, reinterpret_cast<void**>(&comp5))) || !comp5) return false;
        if (FAILED(compositor_->QueryInterface(kIidICompositor6, reinterpret_cast<void**>(&comp6))) || !comp6) {
            comp5->Release();
            return false;
        }

        hr = comp5->CreateRoundedRectangleGeometry(&sl.rrect);
        comp5->Release();
        if (FAILED(hr) || !sl.rrect) { comp6->Release(); return false; }

        ICompositionGeometryAbi* geom = nullptr;
        hr = sl.rrect->QueryInterface(kIidICompositionGeometry, reinterpret_cast<void**>(&geom));
        if (FAILED(hr) || !geom) { comp6->Release(); return false; }

        hr = comp6->CreateGeometricClipWithGeometry(geom, &sl.clip);
        geom->Release();
        comp6->Release();
        if (FAILED(hr) || !sl.clip) return false;

        ICompositionClipAbi* base_clip = nullptr;
        hr = sl.clip->QueryInterface(kIidICompositionClip, reinterpret_cast<void**>(&base_clip));
        if (FAILED(hr) || !base_clip) return false;

        sl.visual->put_Clip(base_clip);
        base_clip->Release();

        sl.sprite->put_Brush(blur_brush_expanded_);
        sl.using_compact_brush = false;
        sl.visual->put_IsVisible(0);
        hr = children->InsertAtTop(sl.visual);
        return SUCCEEDED(hr);
    }

    bool ensure_swap_chain(int px_w, int px_h) {
        if (!dxgi_factory_ || !d3d_device_ || !d2d_ctx_ || !compositor_ || !ui_sprite_ || !ui_vis_) return false;

        d2d_ctx_->SetTarget(nullptr);
        if (d2d_target_bmp_) { d2d_target_bmp_->Release(); d2d_target_bmp_ = nullptr; }

        if (!swap_chain_) {
            DXGI_SWAP_CHAIN_DESC1 desc {};
            desc.Width = static_cast<UINT>(px_w);
            desc.Height = static_cast<UINT>(px_h);
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.Stereo = FALSE;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 3;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

            HRESULT hr = dxgi_factory_->CreateSwapChainForComposition(d3d_device_, &desc, nullptr, &swap_chain_);
            if (FAILED(hr) || !swap_chain_) return false;

            ICompositorInteropAbi* interop = nullptr;
            hr = compositor_->QueryInterface(kIidICompositorInterop, reinterpret_cast<void**>(&interop));
            if (FAILED(hr) || !interop) return false;

            hr = interop->CreateCompositionSurfaceForSwapChain(swap_chain_, &ui_surface_);
            interop->Release();
            if (FAILED(hr) || !ui_surface_) return false;

            ICompositionSurfaceBrushAbi* sbrush = nullptr;
            hr = compositor_->CreateSurfaceBrushWithSurface(ui_surface_, &sbrush);
            if (FAILED(hr) || !sbrush) return false;
            sbrush->put_Stretch(0 /* CompositionStretch_None */);

            hr = sbrush->QueryInterface(kIidICompositionBrush, reinterpret_cast<void**>(&ui_brush_));
            sbrush->Release();
            if (FAILED(hr) || !ui_brush_) return false;

            ui_sprite_->put_Brush(ui_brush_);
        } else {
            HRESULT hr = swap_chain_->ResizeBuffers(0, static_cast<UINT>(px_w), static_cast<UINT>(px_h),
                                                    DXGI_FORMAT_B8G8R8A8_UNORM, 0);
            if (FAILED(hr)) return false;
        }

        IDXGISurface* back_surf = nullptr;
        HRESULT hr = swap_chain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(&back_surf));
        if (FAILED(hr) || !back_surf) return false;

        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        hr = d2d_ctx_->CreateBitmapFromDxgiSurface(back_surf, &bp, &d2d_target_bmp_);
        back_surf->Release();
        if (FAILED(hr) || !d2d_target_bmp_) return false;

        d2d_ctx_->SetTarget(d2d_target_bmp_);
        ui_vis_->put_Offset({0.0f, 0.0f, 0.0f});
        ui_vis_->put_Size({static_cast<float>(px_w), static_cast<float>(px_h)});
        sc_w_ = px_w;
        sc_h_ = px_h;
        return true;
    }

    HWND hwnd_ = nullptr;
    ID2D1Factory1* d2d_factory_ = nullptr;
    IUnknown* dq_ctrl_ = nullptr;
    ID3D11Device* d3d_device_ = nullptr;
    ID3D11DeviceContext* d3d_ctx_ = nullptr;
    IDXGIFactory2* dxgi_factory_ = nullptr;
    ID2D1Device* d2d_device_ = nullptr;
    ID2D1DeviceContext* d2d_ctx_ = nullptr;
    IDXGISwapChain1* swap_chain_ = nullptr;
    ID2D1Bitmap1* d2d_target_bmp_ = nullptr;

    ICompositorAbi* compositor_ = nullptr;
    IDesktopWindowTargetAbi* desktop_target_ = nullptr;
    IContainerVisualAbi* root_container_ = nullptr;
    IVisualAbi* root_vis_ = nullptr;
    IInspectableAbi* host_backdrop_ = nullptr;
    ICompositionBrushAbi* blur_brush_expanded_ = nullptr;
    ICompositionBrushAbi* blur_brush_compact_ = nullptr;

    static constexpr int kMaxBlurSlots = 5;
    BlurSlot slots_[kMaxBlurSlots];

    ISpriteVisualAbi* ui_sprite_ = nullptr;
    IVisualAbi* ui_vis_ = nullptr;
    ICompositionSurfaceAbi* ui_surface_ = nullptr;
    ICompositionBrushAbi* ui_brush_ = nullptr;

    int sc_w_ = 0;
    int sc_h_ = 0;
    bool initialized_ = false;
    const char* fail_stage_ = "none";
    HRESULT fail_hr_ = S_OK;
};

} // namespace win_comp
} // namespace piko
