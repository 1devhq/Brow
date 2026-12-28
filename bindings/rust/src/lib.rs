//! Single-threaded safe wrapper over the native Brow C ABI.
//! Use any JSON library with this API; the crate has no external dependencies.
use std::{ffi::{c_char, c_int, c_void, CStr, CString}, fmt, marker::PhantomData, panic::{catch_unwind, AssertUnwindSafe}, ptr, rc::Rc};

pub const ABI_VERSION: u32 = 0x00010000;
pub const FEATURE_GUI: u32 = 1;
type Handle = *mut c_void;
type ActionFn = unsafe extern "C" fn(Handle, *const c_char, *const c_char, *const c_char, Handle) -> c_int;

extern "C" {
    fn brow_abi_version() -> u32;
    fn brow_features() -> u32;
    fn brow_last_error() -> *const c_char;
    fn brow_string_free(value: *mut c_char);
    fn brow_app_create(project: *const c_char, cb: Option<ActionFn>, user: Handle, out: *mut Handle) -> c_int;
    fn brow_app_destroy(app: Handle) -> c_int;
    fn brow_app_snapshot(app: Handle, out: *mut *mut c_char) -> c_int;
    fn brow_app_state(app: Handle, out: *mut *mut c_char) -> c_int;
    fn brow_app_request(app: Handle, json: *const c_char, out: *mut *mut c_char) -> c_int;
    fn brow_app_activate(app: Handle, id: *const c_char, out: *mut *mut c_char) -> c_int;
    fn brow_app_input(app: Handle, id: *const c_char, value: *const c_char, rev: u64, out: *mut *mut c_char) -> c_int;
    fn brow_app_run(app: Handle, argc: c_int, argv: *const *const c_char) -> c_int;
    fn brow_action_set_patch(result: Handle, patch: *const c_char) -> c_int;
    fn brow_action_reject(result: Handle, message: *const c_char) -> c_int;
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Error(pub String);
impl fmt::Display for Error { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { f.write_str(&self.0) } }
impl std::error::Error for Error {}
pub type Result<T> = std::result::Result<T, Error>;
fn cstr(s: &str) -> Result<CString> { CString::new(s).map_err(|_| Error("NUL in string".into())) }
fn status(code: c_int) -> Result<()> {
    if code == 0 { return Ok(()); }
    let p = unsafe { brow_last_error() };
    let message = if p.is_null() { "Brow API failed".into() } else { unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned() };
    Err(Error(message))
}
pub fn features() -> u32 { unsafe { brow_features() } }
type Handler = dyn FnMut(&str, &str, &str) -> std::result::Result<String, String>;
struct Callback(Box<Handler>);
unsafe extern "C" fn trampoline(user: Handle, id: *const c_char, state: *const c_char, params: *const c_char, result: Handle) -> c_int {
    let outcome = catch_unwind(AssertUnwindSafe(|| {
        let h = unsafe { &mut *user.cast::<Callback>() };
        let id = unsafe { CStr::from_ptr(id) }.to_str().map_err(|e| e.to_string())?;
        let state = unsafe { CStr::from_ptr(state) }.to_str().map_err(|e| e.to_string())?;
        let params = unsafe { CStr::from_ptr(params) }.to_str().map_err(|e| e.to_string())?;
        (h.0)(id, state, params)
    }));
    match outcome {
        Ok(Ok(patch)) => match cstr(&patch) {
            Ok(value) => unsafe { brow_action_set_patch(result, value.as_ptr()) },
            Err(_) => -1,
        },
        failure => {
            let msg = match failure { Ok(Err(msg)) => msg, _ => "Host callback panicked".into() };
            if let Ok(value) = cstr(&msg) { unsafe { brow_action_reject(result, value.as_ptr()); } }
            -1
        }
    }
}

/// Owns an app and its optional callback. Not Send or Sync: SDL and the kernel
/// must be used on the creator thread (GUI on the platform main thread).
pub struct App {
    handle: Handle,
    _callback: Option<Box<Callback>>,
    _thread: PhantomData<Rc<()>>,
}
impl App {
    pub fn from_json(project: &str) -> Result<Self> { Self::create(project, None) }
    /// The callback returns a JSON object patch of existing state keys.
    /// It must be pure: previews and rolled-back batches can invoke it.
    pub fn with_handler<F>(project: &str, handler: F) -> Result<Self>
    where F: FnMut(&str, &str, &str) -> std::result::Result<String, String> + 'static {
        Self::create(project, Some(Box::new(Callback(Box::new(handler)))))
    }
    fn create(project: &str, mut callback: Option<Box<Callback>>) -> Result<Self> {
        if unsafe { brow_abi_version() } >> 16 != ABI_VERSION >> 16 { return Err(Error("Incompatible Brow ABI".into())); }
        let project = cstr(project)?;
        let (cb, data): (Option<ActionFn>, Handle) = match callback.as_mut() {
            Some(h) => (Some(trampoline), (&mut **h as *mut Callback).cast()),
            None => (None, ptr::null_mut()),
        };
        let mut handle = ptr::null_mut();
        status(unsafe { brow_app_create(project.as_ptr(), cb, data, &mut handle) })?;
        if handle.is_null() { return Err(Error("Null app handle".into())); }
        Ok(Self { handle, _callback: callback, _thread: PhantomData })
    }
    fn output(&mut self, call: impl FnOnce(Handle, *mut *mut c_char) -> c_int) -> Result<String> {
        let mut p = ptr::null_mut();
        status(call(self.handle, &mut p))?;
        if p.is_null() { return Err(Error("Missing Brow output".into())); }
        let result = unsafe { CStr::from_ptr(p) }.to_str().map(str::to_owned).map_err(|e| Error(e.to_string()));
        unsafe { brow_string_free(p); }
        result
    }
    pub fn snapshot(&mut self) -> Result<String> { self.output(|a,p| unsafe { brow_app_snapshot(a,p) }) }
    pub fn state(&mut self) -> Result<String> { self.output(|a,p| unsafe { brow_app_state(a,p) }) }
    pub fn request(&mut self, request: &str) -> Result<String> {
        let request = cstr(request)?;
        self.output(|a,p| unsafe { brow_app_request(a,request.as_ptr(),p) })
    }
    pub fn activate(&mut self, id: &str) -> Result<String> {
        let id=cstr(id)?; self.output(|a,p| unsafe { brow_app_activate(a,id.as_ptr(),p) })
    }
    pub fn input(&mut self, id: &str, json: &str, expected_revision: u64) -> Result<String> {
        let id=cstr(id)?;let value=cstr(json)?;
        self.output(|a,p| unsafe { brow_app_input(a,id.as_ptr(),value.as_ptr(),expected_revision,p) })
    }
    pub fn run(&mut self, args: &[&str]) -> Result<i32> {
        let storage: Vec<CString> = args.iter().map(|s| cstr(s)).collect::<Result<_>>()?;
        let argv: Vec<*const c_char> = storage.iter().map(|s| s.as_ptr()).collect();
        let len = c_int::try_from(argv.len()).map_err(|_| Error("Too many arguments".into()))?;
        let rc=unsafe { brow_app_run(self.handle,len,argv.as_ptr()) };
        if rc<0 { status(rc)?; } Ok(rc)
    }
}
impl Drop for App { fn drop(&mut self) { unsafe { brow_app_destroy(self.handle); } } }

#[cfg(test)]
mod tests {
    use super::*;
    const COUNTER: &str = include_str!("../../../examples/projects/counter.brow.json");
    const HOST: &str = include_str!("../../../examples/projects/host.brow.json");
    #[test]
    fn counter_and_revision() {
        let mut app=App::from_json(COUNTER).unwrap();
        assert!(app.state().unwrap().contains("\"count\":0"));
        assert!(app.activate("inc").unwrap().contains("\"ok\":true"));
        assert!(app.state().unwrap().contains("\"count\":1"));
        assert!(app.input("enabled","false",0).unwrap().contains("STALE_REVISION"));
    }
    #[test]
    fn callback_and_preview() {
        let mut app=App::with_handler(HOST,|id,_,_| {
            assert_eq!(id,"double");
            Ok("{\"count\":42}".into())
        }).unwrap();
        assert!(app.request(r#"{"op":"invoke","expected_rev":0,"preview":true,"call":{"action":"double"}}"#).unwrap().contains("\"ok\":true"));
        assert!(app.state().unwrap().contains("\"count\":0"));
        assert!(app.activate("double").unwrap().contains("\"ok\":true"));
        assert!(app.state().unwrap().contains("\"count\":42"));
        assert!(App::from_json(HOST).is_err());
    }
}
