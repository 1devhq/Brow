"""Brow's versioned native C ABI, with no third-party runtime Python dependencies."""
import ctypes as C
import ctypes.util
import json
import os

__version__ = "0.1.0"
ABI_VERSION = 0x00010000
FEATURE_GUI = 1
_PTR = C.c_void_p
_STR = C.c_char_p
_CALLBACK = C.CFUNCTYPE(C.c_int, _PTR, _STR, _STR, _STR, _PTR)


class BrowError(RuntimeError):
    """Native API failure (semantic rejections are returned as protocol JSON)."""


def _json(value):
    return json.dumps(value, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode("utf-8")


def _text(value):
    if not isinstance(value, str) or "\0" in value:
        raise ValueError("expected a string without NUL")
    return value.encode("utf-8")


class Library:
    def __init__(self, path=None):
        path = path or os.environ.get("BROW_LIBRARY") or ctypes.util.find_library("brow_abi")
        if not path:
            raise BrowError("Set BROW_LIBRARY to the built brow_abi shared library")
        # Keep Windows DLL dependency search scoped to the actual library directory.
        self._dll_directory = None
        if os.name == "nt" and os.path.isabs(os.fspath(path)):
            self._dll_directory = os.add_dll_directory(os.path.dirname(os.fspath(path)))
        self.dll = C.CDLL(os.fspath(path))
        def bind(name, args, result=C.c_int):
            fn = getattr(self.dll, name)
            fn.argtypes, fn.restype = args, result
        bind("brow_abi_version", [], C.c_uint32)
        bind("brow_features", [], C.c_uint32)
        bind("brow_last_error", [], _STR)
        bind("brow_string_free", [_PTR], None)
        bind("brow_app_create", [_STR, _CALLBACK, _PTR, C.POINTER(_PTR)])
        bind("brow_app_destroy", [_PTR])
        for name in ("snapshot", "state"):
            bind("brow_app_" + name, [_PTR, C.POINTER(_PTR)])
        for name in ("request", "activate"):
            bind("brow_app_" + name, [_PTR, _STR, C.POINTER(_PTR)])
        bind("brow_app_input", [_PTR, _STR, _STR, C.c_uint64, C.POINTER(_PTR)])
        bind("brow_app_run", [_PTR, C.c_int, C.POINTER(_STR)])
        bind("brow_action_set_patch", [_PTR, _STR])
        bind("brow_action_reject", [_PTR, _STR])
        if self.dll.brow_abi_version() >> 16 != ABI_VERSION >> 16:
            raise BrowError("Incompatible Brow ABI major version")

    @property
    def features(self):
        return self.dll.brow_features()

    def check(self, code):
        if code != 0:
            msg = self.dll.brow_last_error()
            raise BrowError(msg.decode("utf-8", errors="replace") if msg else "Brow API failed")

    def __del__(self):
        directory = getattr(self, "_dll_directory", None)
        if directory is not None:
            directory.close()


class App:
    """One native app. Use on its creator thread; close it with a context manager.

    callbacks maps host action IDs to functions (state, params) -> state patch.
    Handlers must be pure and may run in previews and rolled-back transactions.
    """
    def __init__(self, project, *, callbacks=None, library=None):
        self.library = library if isinstance(library, Library) else Library(library)
        self._handle = _PTR()
        callbacks = dict(callbacks or {})
        dll = self.library.dll

        def dispatch(_user, action, state, params, result):
            try:
                patch = callbacks[action.decode("utf-8")](json.loads(state), json.loads(params))
                if not isinstance(patch, dict):
                    raise TypeError("host callback must return a state patch dict")
                return dll.brow_action_set_patch(result, _json(patch))
            except BaseException as exc:
                try:
                    message = (str(exc) or type(exc).__name__).replace("\0", "\\0")
                    dll.brow_action_reject(result, message.encode("utf-8", errors="replace")[:4096])
                except BaseException:
                    pass
                return -1

        self._callback = _CALLBACK(dispatch) if callbacks else _CALLBACK()
        source = _text(project) if isinstance(project, str) else _json(project)
        self.library.check(dll.brow_app_create(source, self._callback, None, C.byref(self._handle)))

    def _query(self, name, *args):
        if not self._handle:
            raise BrowError("App closed")
        out = _PTR()
        self.library.check(getattr(self.library.dll, "brow_app_" + name)(self._handle, *args, C.byref(out)))
        try:
            return json.loads(C.string_at(out))
        finally:
            self.library.dll.brow_string_free(out)

    def snapshot(self):
        return self._query("snapshot")

    def state(self):
        return self._query("state")

    def request(self, request):
        return self._query("request", _json(request))

    def invoke(self, action, params=None, *, expected_revision=None, preview=False):
        revision = self.snapshot()["rev"] if expected_revision is None else expected_revision
        return self.request({"op": "invoke", "expected_rev": revision, "preview": preview,
                             "call": {"action": action, "params": params or {}}})

    def activate(self, widget):
        return self._query("activate", _text(widget))

    def input(self, widget, value, *, expected_revision=None):
        revision = self.snapshot()["rev"] if expected_revision is None else expected_revision
        if not isinstance(revision, int) or not 0 <= revision < 2**64:
            raise ValueError("invalid revision")
        return self._query("input", _text(widget), _json(value), revision)

    def run(self, *args):
        if not self._handle:
            raise BrowError("App closed")
        items = [_text(arg) for arg in args]
        argv = (_STR * len(items))(*items)
        rc = self.library.dll.brow_app_run(self._handle, len(items), argv)
        if rc < 0:
            self.library.check(rc)
        return rc

    def close(self):
        if self._handle:
            self.library.check(self.library.dll.brow_app_destroy(self._handle))
            self._handle = _PTR()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
