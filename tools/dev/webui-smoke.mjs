// tools/dev/webui-smoke.mjs
// Reusable Playwright driver for web/GrindByWeight.html during development.
// Never referenced by the shipped page or the firmware build - dev tooling only.
import { chromium } from 'playwright';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const PAGE_PATH = path.join(ROOT, 'web', 'GrindByWeight.html');

const DEFAULT_STATUS = {
  status: 'Connected', mode: 'CLIENT', ssid: 'Kitchen-5G', ip: '192.168.1.42',
  host_url: 'http://grindbyweight.local/', mac: 'A4:CF:12:9B:3E:11', connected: true,
  rssi_dbm: -58, setup_ap: false, version: '1.4.2', build: '80', uptime: 26320,
  heap_free: 172032, heap_total: 327680, reset_reason: 'Power on', ble_enabled: true,
  ble_connected: false, calibrated: true, weight: 0.0, grind_state: 'Idle',
  grind_mode: 'Weight', ota_active: false, ota_progress: 0
};

const DEFAULT_SETTINGS = {
  settings: {
    wifi_startup: true, ble_startup: true, swipe_enabled: false, auto_start: false,
    auto_return: true, logging_enabled: true, grind_mode_index: 0, purge_mode_index: 1,
    purge_amount_g: 1.0, freshness_hours: 8, brightness_normal: 0.9, brightness_screensaver: 0.35
  }
};

// file:// pages can't be intercepted by page.route() - Chromium rejects fetch()
// from a file:// origin before Playwright's network layer ever sees it. Instead,
// override window.fetch directly in the page's own JS context via an init script,
// which runs before web/GrindByWeight.html's own <script> executes.
export async function openPage({ status = DEFAULT_STATUS, settings = DEFAULT_SETTINGS, networks = [] } = {}) {
  const browser = await chromium.launch();
  const page = await browser.newPage();
  const consoleErrors = [];
  page.on('pageerror', (e) => consoleErrors.push('pageerror: ' + e.message));
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push('console: ' + m.text()); });

  await page.addInitScript(({ status, settings, networks }) => {
    const jsonResponse = (obj) => Promise.resolve(new Response(JSON.stringify(obj), {
      status: 200, headers: { 'Content-Type': 'application/json' }
    }));
    window.fetch = function (input, init) {
      const url = typeof input === 'string' ? input : input.url;
      const path = url.split('?')[0];
      const method = ((init && init.method) || 'GET').toUpperCase();
      if (path === '/api/status' && method === 'GET') return jsonResponse(status);
      if (path === '/api/settings' && method === 'GET') return jsonResponse(settings);
      if (path === '/api/settings' && method === 'POST') return jsonResponse({ ok: true });
      if (path === '/api/wifi/scan' && method === 'GET') return jsonResponse({ networks });
      if (path === '/wifi' && method === 'POST') return jsonResponse({ ok: true });
      if (path === '/wifi/clear' && method === 'POST') return jsonResponse({ ok: true });
      return Promise.reject(new Error('unmocked fetch: ' + method + ' ' + url));
    };
  }, { status, settings, networks });

  await page.goto('file://' + PAGE_PATH);
  await page.waitForTimeout(300);
  return { browser, page, consoleErrors };
}

export async function assertNoErrors(consoleErrors, label) {
  if (consoleErrors.length) {
    throw new Error(`[${label}] console/page errors:\n` + consoleErrors.join('\n'));
  }
}
