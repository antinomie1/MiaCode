"""Exercise the real Qt WASM canvas using an actual browser."""
import os
import sys
from playwright.sync_api import sync_playwright, expect

with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.getenv("CHROMIUM_PATH") or None,
        args=["--no-sandbox","--enable-unsafe-swiftshader","--use-angle=swiftshader"])
    page = browser.new_page(viewport={"width":1440,"height":900},accept_downloads=True,locale="en-US")
    page.set_default_timeout(180000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("console", lambda message: print(message.type, message.text, flush=True) if message.type in ("warning","error") else None)
    page.goto(sys.argv[1], wait_until="domcontentloaded")
    page.wait_for_url("**/MiaCode.html",timeout=180000)
    assert page.evaluate("crossOriginIsolated && typeof SharedArrayBuffer !== 'undefined'")
    expect(page.locator("#screen")).to_be_visible(timeout=180000)
    expect(page.locator("canvas").first).to_be_visible(timeout=180000)
    page.wait_for_timeout(7000)
    # Native Qt, not a replacement HTML source editor.
    assert page.locator("#qtspinner").is_hidden()
    assert page.locator("canvas").count()>0
    assert page.locator("textarea#src").count()==0
    # Original Qt welcome wizard and first-run File actions tutorial.
    # A screenshot forces a completed scene-graph frame before input.
    page.screenshot()
    page.mouse.click(808,575)
    page.wait_for_timeout(2500)
    page.screenshot()
    page.mouse.click(313,137)
    page.wait_for_timeout(1200)
    page.screenshot()
    # Use original Open action, a real browser file chooser and an authored
    # synthetic chart with Alpha syntax. No third-party music is shipped.
    fixture = b"&title=OriginalQtSmoke\n&artist=Test\n&first=0\n&lv_5=13\n&inote_5=(120){4}<HS*1.5>1,C,5-1[4:1],,,E\n"
    with page.expect_file_chooser(timeout=30000) as chooser:
        page.mouse.click(586,211)
    chooser.value.set_files({"name":"maidata.txt","mimeType":"text/plain","buffer":fixture})
    page.wait_for_timeout(4000)
    page.screenshot(path=os.environ.get("MIA_SCREENSHOT","miacode-qt-smoke.png"))
    page.mouse.click(700,300)
    page.keyboard.press("End")
    page.keyboard.type(" ")
    page.wait_for_timeout(800)
    with page.expect_download(timeout=30000) as down:
        page.keyboard.press("Control+s")
    saved=down.value.path().read_text()
    assert down.value.suggested_filename=="maidata.txt"
    assert "&title=OriginalQtSmoke" in saved and "<HS*1.5>1,C,5-1[4:1],,,E " in saved,saved
    assert not errors, errors
    print("PASS: original Qt WASM canvas, Scintilla edit, local chart import, Alpha and actual browser download")
    browser.close()
