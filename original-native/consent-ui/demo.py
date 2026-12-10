import argparse
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import sys
from urllib.parse import parse_qs, urlsplit
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent


def consent_config():
    return {
        'show_age_gate': True,
        'show_terms_update': False,
        'show_ads_consent': False,
        'language': 'zh',
        'twoPasses': True,
        'show_app_title': 'true',
        'app_name': 'PvZ 2 SHUTTLE',
    }


def build_consent_info(config=None):
    return json.dumps(consent_config() if config is None else config, ensure_ascii=False)


def load_host():
    event_type = ctypes.WINFUNCTYPE(None, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_long)
    dll = ctypes.WinDLL(str(HERE / 'dist' / 'shuttle-consent.dll'))
    dll.shuttle_consent_open.argtypes = [
        ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p, event_type,
        ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p),
    ]
    dll.shuttle_consent_open.restype = ctypes.c_long
    for method in (dll.shuttle_consent_resize, dll.shuttle_consent_close):
        method.argtypes = [ctypes.c_void_p]
        method.restype = None
    return dll, event_type


class DemoWindow:
    def __init__(self):
        self.dll, event_type = load_host()
        self.callback = event_type(self._consent_event)
        self.form = ctypes.c_void_p()
        self.exit_code = 0
        self.user32 = ctypes.WinDLL('user32', use_last_error=True)
        self.user32.GetMessageW.argtypes = [ctypes.POINTER(wintypes.MSG), wintypes.HWND,
                                            wintypes.UINT, wintypes.UINT]
        self.user32.GetMessageW.restype = ctypes.c_int
        self.user32.TranslateMessage.argtypes = [ctypes.POINTER(wintypes.MSG)]
        self.user32.TranslateMessage.restype = wintypes.BOOL
        self.user32.DispatchMessageW.argtypes = [ctypes.POINTER(wintypes.MSG)]
        self.user32.DispatchMessageW.restype = ctypes.c_ssize_t
        self.user32.PostQuitMessage.argtypes = [ctypes.c_int]
        self.user32.PostQuitMessage.restype = None

    def _consent_event(self, context, uri, error):
        if uri:
            text = uri.decode('utf-8')
            query = parse_qs(urlsplit(text).query)
            if query.get('action') == ['dismiss']:
                print('consent: dismiss (form result received)', flush=True)
                self.close_form()
            else:
                print('consent:', text, flush=True)
        elif error:
            if error & 0xffffffff != 0x800704c7:
                self.exit_code = 1
                print(f'WebView2 error: HRESULT 0x{error & 0xffffffff:08x}',
                      file=sys.stderr, flush=True)
            self.close_form()

    def run(self, html, info):
        result = self.dll.shuttle_consent_open(None, html, info.encode('utf-8'),
                                               self.callback, None, ctypes.byref(self.form))
        if result < 0:
            raise ctypes.WinError(result)
        message = wintypes.MSG()
        try:
            while (result := self.user32.GetMessageW(ctypes.byref(message), None, 0, 0)) > 0:
                self.user32.TranslateMessage(ctypes.byref(message))
                self.user32.DispatchMessageW(ctypes.byref(message))
            if result == -1:
                raise ctypes.WinError(ctypes.get_last_error())
            return self.exit_code
        finally:
            self.close_form()

    def close_form(self):
        if self.form:
            self.dll.shuttle_consent_close(self.form)
            self.form = ctypes.c_void_p()
            self.user32.PostQuitMessage(self.exit_code)


def main():
    parser = argparse.ArgumentParser(description='Display the original SHUTTLE consent form in WebView2.')
    parser.add_argument('--apk', type=Path, default=HERE.parent / 'build' / 'shuttle.apk')
    parser.add_argument('--config', type=Path, help='Use form configuration from a JSON file.')
    args = parser.parse_args()
    with ZipFile(args.apk) as apk:
        html = apk.read('assets/consentform.html')
    info = args.config.read_text(encoding='utf-8-sig') if args.config else build_consent_info()

    ole32 = ctypes.WinDLL('ole32')
    ole32.CoInitializeEx.argtypes = [ctypes.c_void_p, wintypes.DWORD]
    ole32.CoInitializeEx.restype = ctypes.c_long
    ole32.CoUninitialize.argtypes = []
    ole32.CoUninitialize.restype = None
    result = ole32.CoInitializeEx(None, 2)  # COINIT_APARTMENTTHREADED
    if result < 0:
        raise ctypes.WinError(result)
    try:
        # Enable crisp rendering on high-DPI monitors before creating windows.
        ctypes.WinDLL('user32').SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
        return DemoWindow().run(html, info)
    finally:
        ole32.CoUninitialize()


if __name__ == '__main__':
    sys.exit(main())
