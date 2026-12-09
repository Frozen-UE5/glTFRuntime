# UE 5.9 runtime Gaussian renderer

In PowerShell run the installer with the directory containing your .uproject and the directory containing Engine.

```powershell
.\Install-GaussianSplatRuntimeBridge.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.9' -ProjectRoot 'C:\Projects\MyProject'
```

Build the project's Editor and Game targets after installing. The installer creates a project-local copy of your installed Epic GaussianSplat plugin. Existing matching installations are reused. For an existing customized plugin, copy the two files in Source/GaussianSplat, declare `friend struct FGaussianSplatRuntimeAssetFactory;` in UGaussianSplat, and add Engine/Source/Runtime/Renderer/Internal to the private include paths in GaussianSplatSceneViewExtension.Build.cs.

The adapter builds one transient native asset per primitive. The registered component is actor-owned and uses the standard Gaussian scene renderer. Geometry, per-splat quaternion, anisotropic scale, opacity and SH coefficients are preserved. The runtime builds single-level culling clusters and uploads full-precision data. The game thread performs component creation and the CPU data conversion. The code accepts display sRGB Rec.709 at SH degrees zero through three and linear-display Rec.709 at degree zero. A higher-degree linear-color primitive returns a rendering error because the native color shader applies an sRGB transfer after evaluating SH.

Supply a component-relative transform in UE space. For a standard glTF basis the component positions are (-z,x,y) multiplied by UnitsPerMeter. With the legacy PLY basis they are (z,x,-y) times UnitsPerMeter. In both cases the shader evaluates SH with its original data-space view direction. The data constructor expects linear scales, unit XYZW quaternion rotations, opacity in [0,1], and a per-splat array of RGB SH coefficients in increasing degree and order. The native splat component renders appearance. It supplies no collision surface for waypoint picks.