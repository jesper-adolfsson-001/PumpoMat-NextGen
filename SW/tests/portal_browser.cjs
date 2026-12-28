// Optional end-to-end browser check, launched by portal_tests --browser.
const { chromium } = require('playwright');
const assert = require('node:assert/strict');
const fs = require('node:fs');

async function run() {
  const url = fs.readFileSync(0, 'utf8');
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  try {
    const page = await browser.newPage({ viewport: { width: 390, height: 844 }, isMobile: true, hasTouch: true });
    page.setDefaultTimeout(7000);
    const issues = [];
    page.on('pageerror', e => issues.push(e.name));
    page.on('request', request => {
      if (new URL(request.url()).origin !== new URL(url).origin || request.url().includes('demo')) issues.push('unexpected URL');
    });
    // Simulate the ESP32's asynchronous first scan, then use the real listener.
    let scanRequests = 0;
    await page.route('**/scan', route => ++scanRequests === 1
      ? route.fulfill({ json: { scanning: true } }) : route.continue());
    await page.goto(url);
    const at = id => page.locator('#' + id);
    const click = id => at(id).click();
    const shot = name => page.screenshot({ path: 'portal-' + name + '.png', fullPage: true });
    await page.getByRole('button', { name: /Sprinkl Home/ }).waitFor();
    assert.equal(scanRequests, 2);
    assert.equal(new URL(page.url()).hash, '');
    await shot('networks');
    assert.equal(await page.getByText('Greenhouse').count(), 0);
    await click('scan');
    await page.getByRole('button', { name: /Guest/ }).click();
    assert.equal(await at('secret').isVisible(), false);
    await page.getByRole('button', { name: /Sprinkl Home/ }).click();
    await at('password').fill('short');
    await click('connect');
    await page.getByText(/Enter a password/).waitFor();
    await at('password').fill('wrong-key');
    await click('show');
    assert.equal(await at('password').getAttribute('type'), 'text');
    await click('show');
    await click('connect');
    await page.getByText(/Incorrect password/).waitFor();
    await shot('retry');
    await page.setViewportSize({ width: 320, height: 640 });
    await page.getByRole('button', { name: /Other network/ }).click();
    await click('connect');
    await page.getByText(/Enter a network name/).waitFor();
    await at('ssid').fill('Greenhouse');
    await at('password').fill('plants-demo');
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
    assert.equal(await at('error').isVisible(), false);
    await shot('hidden');
    await click('connect');
    await page.getByText(/Getting an IP/).waitFor();
    await page.getByText('Connected', { exact: true }).waitFor();
    assert.match(await at('detail').textContent(), /Greenhouse/);
    await shot('connected');
    assert.deepEqual(issues, []);
    console.log('Browser setup passed at 390 and 320 pixels.');
  } finally {
    await browser.close();
  }
}
run().catch(e => { console.error(e.name, e.message.split('\n')[0].replace(/#.*/, '#…')); process.exitCode = 1; });
