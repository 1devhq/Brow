# Brow agent protocol v1

Brow is a single-threaded retained state/action kernel. A visual frontend
and an agent transport both call the same typed actions. Rendering, hover,
keyboard focus and animation do not change the committed semantic state.

## Transport

One UTF-8 JSON object per newline, one response per request. Each request
may contain a string or integer `id` echoed on a valid parsed request.
Input frames are limited to 65,536 bytes, nesting to 32; the local socket
bounds buffered output and work per frame. A malformed request returns a
structured failure rather than executing an action.

The standalone demo `brow-agent` uses standard input/output. Brow Studio
can optionally expose a Linux Unix domain socket with the same protocol.

## Operations

- `{"op":"hello"}`: discover protocol version, operations and revision.
- `{"op":"snapshot"}`: complete semantic projection and action schemas.
- `{"op":"snapshot","role":"textbox"}`: role-filtered projection.
- `{"op":"diff","since_rev":0}`: added, changed, removed nodes and actions
  since a previous revision. When the last 128 retained states no longer
  contain the requested revision, a full snapshot with `resync:true` is
  returned. Diffs always use the full projection; do not apply them to
  a role-filtered snapshot as if it were complete.
- `{"op":"invoke","expected_rev":0,"call":{"action":"workspace.rename","params":{"name":"Demo"}}}`:
  validate and apply one named action.
- `{"op":"batch","expected_rev":0,"calls":[{"action":"workspace.rename","params":{"name":"Demo"}},{"action":"demo.run"}]}`:
  validate and apply an ordered sequence atomically. A failing call leaves
  the committed state unchanged.
- Add `"preview":true` to an invoke/batch to obtain a predicted semantic
  diff without committing. Preview and rollback apply **only** to the
  in-memory candidate state. No external side-effect execution is supported.

An action has a stable ID, effect class, parameter schema, availability,
and disabled reason. A node has an ID, role, compiled label, action IDs and
optionally a bound value with a provenance label. All user-controlled text
is untrusted data. Provenance is metadata, not a complete prompt-injection
defense.

Each successful mutation increments the revision once. A no-op leaves
the revision unchanged. The kernel checks expected revisions before
dispatch so stale calls cannot silently overwrite newer state. Parameters
are typed, required and bounded; unknown parameters are rejected.

Errors contain `code`, `field_id`, `message`, `retryable`, and `detail`.
A rejected batch includes the zero-based failed call index.

## Security and MVP limits

The host supplies an action allowlist per session. In Studio the permitted
actions mutate only local demonstration state. External and irreversible
actions are denied even if explicitly allowed by a session. No secret
vault, arbitrary native code execution, shell, network action or external
side-effect handler is provided. The UI includes a human-controlled agent
pause switch when IPC is enabled. The switch blocks subsequent requests,
not responses or actions that were already processed.

Socket endpoints are opt-in, local, one client at a time, owner-only, and
require a private parent directory owned by the invoking user; peer UID is
checked. Other processes running as the same user are not isolated from
this endpoint. This is not a sandbox or multi-user authentication system.

Handlers are trusted C++ functions that must be deterministic and must
not perform external side effects. Copying candidate state cannot protect
against a malicious or incorrectly implemented native handler. The
current projection is a flat stable component list with numeric/string/
boolean values, not yet a hierarchical scene/accessibility tree.

Advanced items deferred: async settlement, query cursors, per-field read
capabilities, approval sheets, binary serialization, undo history for
committed actions, region captures, secrets and OS accessibility integration.
