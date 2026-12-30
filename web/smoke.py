"""Real browser smoke of HTML under a project prefix + compiled C++ worker."""
import io, os, sys, wave
from playwright.sync_api import sync_playwright, expect
fixture="""&title=Web smoke
&first=0.25
&custom=keep
&lv_3=8
&inote_3=(120){4}2,4,E
&lv_5=13
&inote_5=(120){4}<HS*1.5>1,C,5-1[4:1],,,E
"""
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=os.getenv("CHROMIUM_PATH") or None,args=["--no-sandbox"])
    page=browser.new_page(accept_downloads=True)
    page.set_default_timeout(30000)
    failures=[]
    page.on("pageerror",lambda e: failures.append(str(e)))
    page.goto(sys.argv[1],wait_until="domcontentloaded")
    expect(page.locator("#status")).to_contain_text("WASM 已就绪",timeout=90000)
    page.locator("#file").set_input_files({"name":"maidata.txt","mimeType":"text/plain","buffer":fixture.encode()})
    expect(page.locator("#status")).to_contain_text("Web smoke")
    expect(page.locator("#stats")).to_contain_text("3 个物件")
    page.select_option("#diff","3")
    expect(page.locator("#stats")).to_contain_text("2 个物件")
    page.select_option("#diff","5")
    expect(page.locator("#stats")).to_contain_text("3 个物件")
    with page.expect_download() as down: page.click("#save")
    assert down.value.suggested_filename=="maidata.txt" and down.value.path().read_text()==fixture
    page.click("#muri")
    page.wait_for_function("!document.querySelector('#messages').textContent.includes('语法通过')")
    page.click("#play")
    page.wait_for_function("parseFloat(document.querySelector('#seek').value) > 0.1")
    page.click("#play")
    with io.BytesIO() as sample:
        with wave.open(sample, "wb") as wav:
            wav.setparams((1,2,8000,0,"NONE","not compressed"))
            wav.writeframes(bytes(8000*2))
        page.locator("#af").set_input_files({"name":"silence.wav","mimeType":"audio/wav","buffer":sample.getvalue()})
    expect(page.locator("#audioPick")).to_have_text("silence.wav")
    page.click("#play")
    page.wait_for_function("parseFloat(document.querySelector('#seek').value)>0.4")
    if page.locator("#play").inner_text()=="暂停": page.click("#play")
    page.click("#normalize")
    expect(page.locator("#src")).not_to_have_value(fixture)
    normalized=page.locator("#src").input_value()
    assert "&custom=keep" in normalized and "&inote_3=" in normalized and "&inote_5=" in normalized,normalized
    page.locator("#src").fill(fixture.replace("<HS*1.5>","<HS*oops>"))
    page.wait_for_function("!document.querySelector('#stats').textContent.includes('· 0 错误')")
    # Ask the actual compiled bridge about timing and Alpha status, independent
    # of DOM wording. A JS-only replacement or dead slide resource fails here.
    res=page.evaluate("""async (text)=>{const w=new Worker('./worker.js',{type:'module'});try{return await new Promise((ok,fail)=>{w.onmessage=e=>{if(e.data.error)fail(Error(e.data.error));else ok(e.data.reply)};w.onerror=fail;w.postMessage({seq:1,request:{cmd:'parse',text,id:5}});});}finally{w.terminate();}}""",fixture)
    assert res["notes"][0]["hs"]==1.5 and res["first"]==0.25, res
    assert any(any(len(p)>1 for p in n["paths"]) for n in res["notes"])
    page.set_viewport_size({"width":390,"height":844})
    assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
    assert not failures,failures
    print("PASS: WASM/Alpha + slide geometry, local file round trip, difficulty, validation, Muri, playback, local WAV, normalization, mobile layout")
    browser.close()
