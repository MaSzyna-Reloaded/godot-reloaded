# Patches

Changes to Godot that a module cannot make - they change the renderer, `RenderingServer` or
`core/`. Each is a pull request of godotengine/godot, as its `gh pr diff`, or a fix of our own,
named `<order>-<pull request>-<what it fixes>.patch` or `<order>-local-<what it fixes>.patch`. The
`Makefile` applies them in the order the four digits of `<order>` give - a patch built on another
comes after it - to the clone of the version's -stable tag (`flake.nix`, `upgrade.godot.version`). A patch added or changed is a new commit, so
a new build and a new release `<version>-<commit>`.

A patch goes when the Godot version it is merged into is the one built. What can be a class of its
own goes into a module of `modules/` instead (`0014` became `modules/reloaded_texture_streaming`).

* `0001-117669-auto-exposure-histogram.patch` - godotengine/godot#117669: auto exposure measures the
  picture by a histogram of its luminance (Rec. 709) in log2 steps between the min and max
  sensitivity and takes its log average (godotengine/godot-proposals#3080). Without it the
  picture's plain average of `max(r, g, b)` was measured: a bright window or the sky in a part of
  the picture pulled it all up, so no scale and sensitivities kept both a dark interior and the
  bright outside right
* `0002-118329-sdfgi-ambient-light.patch` - godotengine/godot#118329: SDFGI takes the environment's
  ambient light as the forward pass does (godotengine/godot#55104). Without it the ground within
  SDFGI's cascades, a cube around the camera, is darker than beyond them - with the reflections
  kept the sky's: the ambient light is diffuse only, as in the forward pass; the probes record
  where their rays reached the sky (the history's alpha) and the store pass gives the radiance the
  sky back there. Without it water within the cascades reflected the ambient colour - a grey,
  warm square on every river
* `0003-local-auto-exposure-metering.patch` - on `0001`, auto exposure measures as Unreal Engine's
  histogram does: a pixel darker than the min sensitivity is counted at it, not left out (below a
  luminance of 0.005); the darkest pixels, in percent of the picture
  `RenderingServer.camera_attributes_set_auto_exposure_low_percent()` (10 by default; no property
  of `CameraAttributes`), and the brightest 10% (`HIGH_PERCENT`) are left out of the log average;
  the middle of the picture counts four times as much as its corners (center-weighted metering,
  `CENTER_WEIGHT`); and the exposure adapts in log2 luminance, up and down alike. Without it an
  evening's dark ground went out of the measure, and its sky and lamps alone darkened the picture
  to black; a dark frame at the edges of the picture brightened it all
* `0004-local-resource-loader-gdscript-deadlock.patch` - a load waiting on a resource another thread
  loads (`ResourceLoader::_run_load_task()`, its sleeping wait) releases the mutexes the thread
  allows unlocking, as a wait within the WorkerThreadPool does. Without it a scene loaded with
  `load_threaded_request()` hung at random, forever: a script compiled in it held
  `GDScriptCache`'s mutex while it waited on the scene it preloads, and the worker loading that
  scene waited on the same mutex for the scene's own script. A project of 256 such preloads hung
  11 runs in 30 without it, none in 100 with it
* `0005-local-sdfgi-transparent-reflections.patch` - a transparent material within SDFGI's cascades
  takes the sky's reflection as smooth as it is (`min(1, roughness * 5)`, as `gi.glsl` does where
  an opaque surface's traced ray reaches the sky), and its reflection goes into the sky's at the
  last cascade, where `scene_forward_clustered.glsl` overwrote the blend. Without it water had a
  hard edge where SDFGI ends: blurred, darker probe reflections within, the sky beyond
* `0006-local-sdfgi-sharp-reflections.patch` - on `0005`, a surface within SDFGI's cascades takes
  its reflection from the probes only as its lobe grows as wide as their texels (some 30 degrees,
  `SDFGI_OCT_SIZE` 6): from a roughness of 0.35, all of it from 0.6
  (`SDFGI_PROBE_ROUGHNESS_FROM`, `SDFGI_PROBE_ROUGHNESS_FULL`), the opaque surfaces' (`gi.glsl`)
  as the transparent ones'. Below, the reflection is traced through the distance field and the
  sky's is taken where the ray leaves it. Without it a smooth surface of a roughness of 0.2 and
  more - water raised by a wind - took a blur of everything around it from the probes, darker and
  duller than the sky's reflection beyond the cascades: a hard square on every lake. A traced ray
  takes as a hit only what it comes nearer to than it starts from the surface it leaves
  (`start_clearance`): the hit's softness grows to some 4 cells with the roughness, farther than
  the ray's start is pushed off its own surface, and water of a roughness of 0.15 and more traced
  its reflection into itself - dark within the cascades, the same square
* `0007-119867-tighter-directional-shadowmap-draw-rect.patch` - godotengine/godot#119867 (on
  godotengine/godot#119705, numerical stability of directional shadows far from the world origin):
  a directional light's shadow pass only draws the texel-snapped bounding rectangle of the camera
  frustum it actually covers within the stabilized, sphere-sized shadow map, instead of the whole
  square - GPU time, not resolution: the sampled texel density, `shadow_texel_size` and the
  cascades' world-space footprint are unchanged. The pull request's own `gh pr diff`, unchanged
* `0008-local-directional-shadow-split-stability.patch` - on `0007`, for every split: drops its
  tighter draw rect (`USE_TIGHTER_DRAW_RECT`, `normalized_render_bounds` now always the full rect)
  and the far plane's snap to steps of `frustum_circumscribing_radius` (godotengine/godot#119705).
  Both are safe at Godot's own default cascade distances, but a split given a short distance to
  sharpen close-up content flickered with them, a motionless camera too. The square the tighter
  rect would have saved GPU time on is small at a short split distance; the far plane snap bought
  nothing a texel-grid-snapped x/y did not already give
* `0009-local-directional-shadow-snap-hysteresis.patch` - on `0008`: the stabilized sphere's
  `Math::snapped()` re-centers the sampled square the instant the camera frustum's centroid
  crosses a single texel-grid line - at a short split distance only centimetres away, so ordinary
  camera motion crosses it often and the shadow jumps a frame each time. A cascade keeps its last
  center until the camera has drifted `HYSTERESIS_UNITS` (8) grid lines past it, and the sampled
  square grows by the same margin so it still contains the frustum while its center is stale: a
  fixed, tiny fraction of the square at any split distance. When the drift is more than one
  margin, the center moves one margin closer and re-snaps, every frame - the shadow slides to catch
  up instead of popping; when even that leaves the frustum outside the margin, the center jumps
  the rest of the way at once. Adds the per-cascade center and a valid flag to
  `InstanceLightData`, the first state `_light_instance_setup_directional_shadow` keeps from one
  frame to the next. A fast orbit of the camera is absorbed; sustained travel in one direction
  only gets time, never immunity - which `0010` is for
* `0010-local-directional-shadow-cascade-anchor.patch` - on `0009`: a new RenderingServer call,
  `instance_light_set_shadow_cascade_anchor(light_instance, origin, enabled)`, lets every cascade
  of a directional light's shadow read, snap and step its grid position relative to a world-space
  point the caller supplies instead of the raw camera frustum centroid. A camera rigidly mounted to
  something moving, anchored to it, then reads as standing still however far or fast it travels,
  which removes `0009`'s travel term outright: `0009`'s hysteresis still applies to whatever drift
  is left between the camera and its anchor. Disabled (the plain frustum centroid, exactly as
  before) unless a caller turns it on; a plain Godot has no such method, so a caller checks
  `RenderingServer.has_method()` first. It takes a bare point: which one, and when, is the caller's
* `0011-local-directional-shadow-penumbra.patch` - a directional light's soft shadow (a
  `light_angular_distance` above 0 and a `shadow_blur` above 0) is as dark as the light's hard one
  where it is in full shadow, and only that one shadow is drawn:
  * its penumbra is as wide as the light's angular size spans over the distance between the
    blocker and the receiver, times the blur (`sample_directional_soft_shadow()`): the search
    radius it is scaled from spans the angle over the receiver's distance from the split's near
    plane, so the penumbra is that radius times the blocker-to-receiver distance over the
    receiver's own distance (`1.0 - pssm_coord.z` in the reversed depth). Godot divided by the
    blocker's distance from the near plane instead, as a point light's PCSS does where the light
    stands at the near plane: a caster near the top of a split's range - a mast, a wire, a roof -
    came out with a penumbra as wide as the whole split. Omni and spot lights keep Godot's
    formula, right for a light that is a point
  * with `directional_shadow_blend_splits` it blends into the next split over the last tenth of
    its own only, as the hard shadow (the PCF path) does. Godot blended it over the whole split
    (`smoothstep(0.0, split.x, depth)`), so halfway into a split half of the shadow was the next,
    coarser split's: two shadows lay over each other, and where they did not meet each was half as
    dark

  Without it any blur above 0 left the sun's shadows pale and doubled while 0 kept them sharp and
  dark
* `0012-local-directional-shadow-atlas-debug-double-precision.patch` - the directional shadow
  atlas's debug draw (`Viewport.DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS`) takes the camera frustum's
  corners from `Projection::get_endpoints()` into a `Vector3` array and converts them to the
  floats of its vertex buffer. Without it `DebugEffects::draw_shadow_frustum()` had them written
  straight into a buffer of 8 x 3 floats, 96 bytes, which a double precision build's `Vector3`s
  overran by as much again every frame of the mode - the heap broken under whatever touched it
  next: `double free or corruption`, segfaults, `corrupted double-linked list`
* `0013-local-directional-shadow-depth-clamp.patch` - a directional light's shadow pass (the one
  that pancakes) is drawn with the rasterizer's depth clamp (`enable_depth_clamp`, a `depth_clamp`
  bit of the Forward+ pipeline key, precompiled for the 16 and 32 bit shadow formats) instead of
  the vertex shader moving every vertex in front of the light's near plane onto it. Godot's
  per-vertex clamp moved one end of a long triangle and not the rest, so the depth interpolated
  across it came out metres too far from the light: a triangle hundreds of metres long - a fence -
  running towards the sun crossed the first split's near plane (2 x the split's radius + the
  pancake size above it, some 40 m) and sank under the ground it should shade, which stayed lit in
  front of the camera while the next split drew the shadow. Clamped per fragment, every fragment
  keeps its own depth and only the ones in front of the near plane end on it. Omni and spot lights
  and the camera's depth prepass keep clipping at the near plane; the mobile renderer and GLES3 are
  untouched. Needs the device's `depthClamp` feature, which Godot enables where the device has it
  (every desktop Vulkan driver does)
* `0014` - none: `RuntimeStreamedTexture2D` is the module `modules/reloaded_texture_streaming`
* `0015-115027-native-motion-blur.patch` - godotengine/godot#115027 at
  `8183952e89a7093477cf0e3447497cc4a0fd635b`, hand-adapted to 4.8-stable after the patches before
  it: Forward+'s native, depth-aware motion blur. It separates object motion, camera translation
  and camera rotation, applies a soft activation threshold, dilates dominant velocities by tile and
  reconstructs the blur with depth tests instead of smearing the whole colour buffer. It also keeps
  previous mesh and particle transforms for their motion vectors
* `0016-local-motion-blur-double-precision.patch` - on `0015`: a fix to the pull request
  godotengine/godot#115027 itself, not to its adaptation here; it applies to the pull request's own
  head as it is, and goes once the pull request has it. The pull request's preprocess shader does
  not know double precision builds. It read the previous frame's camera 16 bytes off and took the
  negated camera origin as it is, so the camera's own motion came out as object motion and the
  ground near the camera blurred at speed. The shader is now compiled with `USE_DOUBLE_PRECISION`
  and takes the camera's movement between the frames from both parts of the split origins
* `0017-local-motion-blur-relative-motion.patch` - on `0016`: another fix to the pull request
  godotengine/godot#115027 itself. It scaled an object's own motion and the camera's movement
  separately and added them back, so where the two cancel out - the interior of a moving object
  around the camera riding in it - turning the camera blurred the interior at the object strength
  with both camera multipliers at zero, and where they add up - an oncoming object seen from a
  moving one - lower camera multipliers took the blur off it. Now a surface that moves in the
  world is blurred by its whole motion relative to the camera at the object multiplier, a static
  one at the camera movement multiplier, and the camera's rotation only ever at its own
* `0018-125355-render-thread-tick-pre-draw.patch` - godotengine/godot#125355: with the separate
  render thread (`rendering/driver/threads/thread_model` Separate), `RenderingServerDefault::tick()`
  and `pre_draw()` go through the render thread's command queue, as every other server call does,
  instead of running on the main thread; single-threaded runs call them directly, as before. Both
  advance physics interpolation, and `MeshStorage::update_interpolation_tick()` uploads a
  MultiMesh's instance buffer (`RD::buffer_update()`). Without it an interpolated MultiMesh failed
  the render thread's guard (`This function (buffer_update) can only be called from the render
  thread`) and raced the render thread's reads: its instances scattered or vanished
  (godotengine/godot#124798)
* `0019-125471-worker-pump-thread-wait.patch` - godotengine/godot#125471: a `WorkerThreadPool`
  thread running a pump task - the RenderingServer, with the separate render thread - takes no other
  task while it waits and hands them on to the other threads (`_notify_threads()`), as it already did
  for queued pump tasks. Without it the render thread, waiting, took a queued threaded resource load;
  a `texture_set_path()` in it flushed the render command queue on that thread and drew a frame
  inside the load, which waited on pipeline compiles that no worker was free to do - every thread
  asleep, for good (3 of 8 launches of a scene of many threaded loads, in the pull request)
* `0020-123391-rendering-device-shutdown-thread.patch` - godotengine/godot#123391: with the
  separate render thread, the main `RenderingDevice` is handed back to the calling thread once the
  render worker has stopped (`RenderingServerDefault::finish()`), before the display server deletes
  it. Without it the device still held the worker's thread id, and quitting reported `This function
  (finalize) can only be called from the render thread` and leaked two ObjectDB instances
  (godotengine/godot#119000). The pull request had changes requested in its review (2026-12-10):
  its diff may still change before it is merged
* `0021-123946-wayland-exit-hang.patch` - godotengine/godot#123946: `WaylandThread::destroy()`
  wakes the Wayland events thread through a pipe of its own, which the thread polls beside the
  display's socket, instead of relying on a `wl_display_roundtrip()` alone. Without it the main
  thread sometimes read the roundtrip's reply itself, the events thread went to sleep in a
  `poll()` with no timeout and never saw that it was done, and the main thread waited for it in
  `events_thread.wait_to_finish()` forever: the process hung on quit, after its extensions were
  already unloaded (godotengine/godot#123059; a core dump of the hung process showed exactly these
  two threads)
