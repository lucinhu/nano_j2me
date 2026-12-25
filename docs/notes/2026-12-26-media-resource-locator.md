# Media `resource://` locator

## The gap

`Manager.createPlayer(String)` handled the two tone locators and refused every
other scheme by name.  `3DBoxing` opens its WAV effects and background MIDI as
`resource://sound/m1.wav` ... `m4.wav` and `resource://sound/bgm.mid`; the
refusal was caught by the title and printed as
`MediaException: unsupported protocol: resource`, leaving it silent.

The reference implementation routes `resource://` through
`Connector.openInputStream(locator)` and then infers the type from the stream.
In this runtime a resource is a JAR entry already held by the loaded
application, so no connector machinery is needed.

## Implementation

`media_createPlayer_url` now recognises the `resource:` prefix and calls
`media_createPlayer_resource`.  The helper:

1. converts the locator to UTF-8 and skips the `resource:` scheme and any
   leading slashes;
2. asks `nj_app_resource()` for the entry in the loaded application;
3. wraps the bytes in `java/io/ByteArrayInputStream`;
4. delegates to the existing `media_createPlayer_stream()` path with a null
   type, so WAV, MIDI and AMR are sniffed exactly as they are for
   `createPlayer(InputStream, null)`.

A missing or empty entry raises
`javax.microedition.io.ConnectionNotFoundException` with the locator as the
message, matching `Connector.openInputStream`.  `Manager.getSupportedProtocols`
now advertises `tone` and `resource`.

All temporary objects are rooted around the construction and playback setup;
there is no new VM or file-scope state.

## Verification

* `tools/make_audio_jar.sh` adds resource-URL, missing-resource and protocol-list
  checks to `AudioDemo`; `test_audio` passes **80 checks, 0 failures**, and its
  existing PCM counters are unchanged because the resource WAV is prefetched
  but not started.
* `3DBoxing.jar` headless (300 frames) exits 0 and logs `initWav End` and
  `initMidiI End` with no `MediaException`.  The corpus gate reports
  `PASS (static picture)`, `passed: 1 failed: 0`.
* Full `ctest --test-dir build --output-on-failure -j4`: **235/235 passed**.

`http://` and `rtsp://` remain refused by name; adding `resource://` does not
claim streaming transport support.
