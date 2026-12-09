# Runtime Gaussian splat import for UE 5.9

This optional Blueprint plugin renders a `KHR_gaussian_splatting` primitive through UE's Gaussian Splat renderer. The core `glTFRuntime` module also exposes `FglTFRuntimeGaussianReader::LoadPrimitive` for C++ callers that only need decoded data.

## Installation

Place this directory beside `glTFRuntime` in the project's `Plugins` directory. Run the installer in `Extras/GaussianSplatRuntimeBridge/Install-GaussianSplatRuntimeBridge.ps1` to install the matching UE 5.9 runtime factory, enable both plugins and rebuild. With stock UE the Blueprint loader returns an explicit factory-unavailable error. Existing glTFRuntime mesh importers continue to work independently.

## Blueprint

1. Call **Make Gaussian Splat Config**. For a GLB that directly preserves a previously imported RH_RDF PLY's vertex coordinates, enable **Match Imported Ply** and use the same scale, normally 100. Use the default configuration for standard glTF scenes.
2. Pass that configuration to **glTF Load Asset From Filename**. For a GLB downloaded or held in memory, the regular glTFRuntime data-loading nodes also work.
3. Call **Load Gaussian Splat Node** for each desired primitive, passing the asset, a live owner actor, optional placement parent, node index and primitive index. **Get Gaussian Splat Primitive Indices** identifies eligible primitives by mesh index. A single-node, single-primitive GLB uses indices `0, 0`. The same mesh may appear on multiple nodes.
4. Check the returned component and error string. It already includes the glTF node and ancestor transforms. Use this component's local coordinates for measurements. Supply a parent representing the overall glTF placement. To place a second instance, call the node again on the second owner.

The call creates components on the game thread. It handles a Gaussian primitive explicitly; the existing generic asset actors continue to use their normal static or skeletal mesh paths. File loading, decoding and allocation of large assets can be noticeable, so load the scene before interaction starts.

## Data conventions

| Setting | Local UE coordinates from GLB `(x,y,z)` |
| --- | --- |
| Default | `UnitsPerMeter * (-z, x, y)` |
| Match Imported Ply | `UnitsPerMeter * (z, x, -y)` |

The decoder preserves raw glTF positions, unit quaternions in XYZW order, linear nonnegative scales, normalized opacity and RGB spherical-harmonic coefficients. Coefficients run degree 0-3 and must form complete consecutive bands. All resolved data is owned by the result. The decoder supports standard index accessors, normalized integer attributes, and the fork's existing interleaved and sparse accessor path. It does not implement SPZ decompression. Rendering uses the capabilities of the installed native bridge; the bridge returns an error for unsupported color profiles.
