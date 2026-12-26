// The Capture page with the real analyzer and the captures of tests/captures, on a page as insecure as on a board.

import { readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import type { AddressInfo } from 'node:net';
import { expect, type Locator, type Page, test } from '@playwright/test';
import { consoleErrors } from './board';
import {
  CAPTURE_INFO,
  type CaptureServer,
  captureServer,
  records,
  smallWindow,
  stubBoard,
  stubCdn,
} from './capture_board';

const PHONE = { width: 390, height: 844 };

let server: CaptureServer;

const button = (page: Page, name: string | RegExp) => page.getByRole('button', { name });
const list = (page: Page) => page.getByRole('grid', { name: 'Frames' });
/** The rows whose first cell is this frame's number. */
const row = (page: Page, number: number): Locator =>
  list(page)
    .getByRole('row')
    .filter({ has: page.getByRole('gridcell', { name: String(number), exact: true }) });
const title = (page: Page, name: string) => page.getByRole('heading', { name, exact: true });

async function openPage(page: Page, cdn: 'ok' | 'blocked' | 'changed' = 'ok'): Promise<string[]> {
  const asked = await stubCdn(page, cdn);
  await stubBoard(page, server);
  await page.goto('/ui/capture');
  await expect(title(page, 'Packet capture').first()).toBeVisible();
  return asked;
}

async function startCapture(page: Page): Promise<void> {
  await button(page, 'Load packet analyzer').click();
  await button(page, 'Start capture').click({ timeout: 25_000 });
  await expect(title(page, 'Live')).toBeVisible();
}

async function capture(page: Page): Promise<void> {
  await openPage(page);
  await startCapture(page);
  server.feed(records('thread'));
  await expect(page.getByText('36 of 48 frames')).toBeVisible({ timeout: 10_000 });
}

test.describe('capture', () => {
  test.beforeEach(async ({ page }) => {
    server = await captureServer(page);
  });
  test.afterEach(() => server.close());

  test('the page is not a secure context', async ({ page }) => {
    await openPage(page);
    expect(await page.evaluate(() => window.isSecureContext)).toBe(false);
  });

  test.describe('load and capture', () => {
    test('nothing goes to the CDN before the button', async ({ page }) => {
      const asked = await openPage(page);
      await expect(button(page, 'Load packet analyzer')).toBeVisible();
      await page.waitForLoadState('networkidle');
      expect(asked).toEqual([]);
      await button(page, 'Load packet analyzer').click();
      await expect(button(page, 'Start capture')).toBeVisible({ timeout: 25_000 });
      expect(asked).toHaveLength(3);
    });

    test('the test captures show decoded frames', async ({ page }) => {
      await capture(page);
      await expect(row(page, 47)).toContainText('CoAP');
      await expect(row(page, 44)).toContainText('Echo (ping) request');
      await expect(page.getByText(/^3 frames could not be decrypted/)).toBeVisible();
      await row(page, 44).click();
      await expect(title(page, 'Frame 44')).toBeVisible();
      await expect(
        page.getByRole('treeitem', { name: /^Internet Protocol Version 6/ }),
      ).toBeVisible();
    });

    test('a selected field stays selected while frames arrive', async ({ page }) => {
      await capture(page);
      await row(page, 44).click();
      await page.getByRole('treeitem', { name: /^Internet Protocol Version 6/ }).click();
      await expect(page.getByRole('treeitem', { selected: true })).toBeVisible();
      server.feed(records('thread', 10));
      await expect(page.getByText('72 of 96 frames')).toBeVisible({ timeout: 10_000 });
      await expect(page.getByRole('treeitem', { selected: true })).toContainText(
        'Internet Protocol Version 6',
      );
    });

    test('a new frame appears within 3 s', async ({ page }) => {
      await capture(page);
      server.feed(records('thread', 10));
      await expect(row(page, 95)).toBeVisible({ timeout: 3000 });
    });
  });

  test('CDN blocked: the error shows, the menu and "In a file" work, the board got no capture request', async ({
    page,
  }) => {
    await openPage(page, 'blocked');
    await button(page, 'Load packet analyzer').click();
    await expect(title(page, 'The packet analyzer could not be loaded')).toBeFocused();
    await expect(page.getByText(/^No capture has started/)).toBeVisible();
    await button(page, 'Save to a file instead').click();
    await expect(button(page, 'In a file')).toHaveAttribute('aria-pressed', 'true');
    await expect(page.getByRole('link', { name: 'Start capture' })).toBeVisible();
    expect(server.started()).toBe(0);
    await page.getByRole('link', { name: 'About' }).click();
    await expect(title(page, 'About').first()).toBeVisible();
  });

  test('changed file: the analyzer is refused', async ({ page }) => {
    await openPage(page, 'changed');
    await button(page, 'Load packet analyzer').click();
    await expect(title(page, 'The packet analyzer was refused')).toBeVisible({ timeout: 25_000 });
    await expect(button(page, 'Start capture')).toHaveCount(0);
  });

  test('keys: the Zigbee capture decodes only after its key is added, and the capture goes on', async ({
    page,
  }) => {
    await openPage(page);
    await startCapture(page);
    server.feed(records('zigbee'));
    await expect(page.getByText(/ of 33 frames$/)).toBeVisible({ timeout: 10_000 });
    await expect(row(page, 30)).not.toContainText('OnOff');

    await button(page, 'Keys').last().click();
    await button(page, 'Add Zigbee key').click();
    await page
      .getByRole('textbox', { name: 'Network key' })
      .fill(CAPTURE_INFO.zigbee.keys[0] ?? '');
    await button(page, 'Add key').click();
    await button(page, 'Close').click();
    await expect(row(page, 30)).toContainText('OnOff', { timeout: 20_000 });

    server.feed(records('zigbee', 10));
    await expect(page.getByText(/ of 66 frames$/)).toBeVisible({ timeout: 10_000 });
    expect(server.started()).toBe(1);
  });

  test.describe('sealed frame', () => {
    /** A server that only counts who reaches it. */
    async function probe() {
      const hits: string[] = [];
      const http = createServer((request, response) => {
        hits.push(request.url ?? '');
        response.end();
      });
      await new Promise<void>((done) => http.listen(0, '127.0.0.1', done));
      const url = `http://127.0.0.1:${(http.address() as AddressInfo).port}`;
      return { hits, url, close: () => http.close() };
    }
    const noCors = (url: string) =>
      fetch(url, { mode: 'no-cors' }).then(
        () => 'sent',
        () => 'refused',
      );

    test('from the worker, a no-cors request reaches no server', async ({ page }) => {
      const { hits, url, close } = await probe();
      const started = page.waitForEvent('worker', { timeout: 30_000 });
      await openPage(page);
      await button(page, 'Load packet analyzer').click();
      const worker = await started;
      await expect(button(page, 'Start capture')).toBeVisible({ timeout: 25_000 });
      expect(await worker.evaluate(noCors, `${url}/worker`)).toBe('refused');
      expect(await page.evaluate(noCors, `${url}/page`)).toBe('sent');
      expect(hits).toEqual(['/page']);
      close();
    });

    test('from the frame, neither a request nor a navigation reaches a server', async ({
      page,
    }) => {
      const { hits, url, close } = await probe();
      await openPage(page);
      await button(page, 'Load packet analyzer').click();
      await expect(button(page, 'Start capture')).toBeVisible({ timeout: 25_000 });
      const frame = page.frames().find((f) => f !== page.mainFrame());
      if (!frame) throw new Error('the analyzer has no frame');
      expect(await frame.evaluate(noCors, `${url}/frame`)).toBe('refused');
      await frame.evaluate((to) => {
        location.href = to;
      }, `${url}/navigation`);
      // The control goes last, so what the frame sent before it would have arrived.
      await page.waitForTimeout(500);
      expect(await page.evaluate(noCors, `${url}/page`)).toBe('sent');
      expect(hits).toEqual(['/page']);
      close();
    });
  });

  test.describe('crash', () => {
    test('the crash capture stops the analyzer, and "Restart analyzer" shows the frames after it', async ({
      page,
    }) => {
      await capture(page);
      server.feed(records('crash', 10));
      await expect(title(page, 'The packet analyzer stopped')).toBeVisible({ timeout: 20_000 });
      await expect(title(page, 'Capturing, not decoding')).toBeVisible();
      server.feed(records('thread', 20));
      await button(page, 'Restart analyzer').click();
      await expect(title(page, 'Live')).toBeVisible({ timeout: 20_000 });
      await expect(
        page.getByText(/are not decoded, because one or more of them stopped the analyzer/),
      ).toBeVisible();
      await expect(row(page, 48 + 15 + 47)).toContainText('CoAP', { timeout: 20_000 });
      expect(server.active()).toBe(true);
    });

    test('"Save .pcap" has all its bytes', async ({ page }) => {
      await capture(page);
      server.feed(records('crash', 10));
      await expect(title(page, 'The packet analyzer stopped')).toBeVisible({ timeout: 20_000 });
      const download = page.waitForEvent('download');
      await button(page, 'Save .pcap').click();
      const file = await (await download).path();
      expect(readFileSync(file).equals(server.sent())).toBe(true);
    });
  });

  test.describe('rolling window with small numbers', () => {
    test('older frames leave, numbers stay, and encrypted frames stay readable', async ({
      page,
    }) => {
      await smallWindow(page, { keep: 19, trimAt: 48, stoppedMax: 48 });
      await openPage(page);
      await startCapture(page);
      server.feed(records('thread'));
      await expect(page.getByText(/^29 older frames have left this page/)).toBeVisible({
        timeout: 10_000,
      });
      await expect(row(page, 44)).toContainText('Echo (ping) request');
      await expect(row(page, 47)).toContainText('CoAP');
      await list(page).press('Home');
      await expect(title(page, 'Frame 31')).toBeVisible();
      await expect(page.getByText(/could not be decrypted/)).toHaveCount(0);
    });

    test('a list that does not follow stays in place', async ({ page }) => {
      await smallWindow(page, { keep: 60, trimAt: 90, stoppedMax: 90 });
      await capture(page);
      await row(page, 44).click();
      await expect(button(page, 'Follow new frames')).toBeVisible();
      const place = async () => {
        const [frame, box] = [await row(page, 44).boundingBox(), await list(page).boundingBox()];
        return Math.round((frame?.y ?? -1) - (box?.y ?? 0));
      };
      const before = await place();
      expect(before).toBeGreaterThan(0);
      server.feed(records('thread', 10));
      // 96 frames arrived: the oldest 36 are gone, from above the rows in view.
      await expect(page.getByText(/^36 older frames have left this page/)).toBeVisible({
        timeout: 10_000,
      });
      await expect.poll(place).toBe(before);
    });
  });

  for (const [size, viewport] of [
    ['a wide screen', { width: 1280, height: 900 }],
    ['phone size', PHONE],
  ] as const) {
    test.describe(`leaving, on ${size}`, () => {
      test.use({ viewport });
      const dialog = (page: Page) => page.getByRole('dialog', { name: 'Stop the capture?' });

      /** From another page, so that Back has somewhere to go. */
      async function captureFromAbout(page: Page): Promise<void> {
        await stubCdn(page, 'ok');
        await stubBoard(page, server);
        await page.goto('/ui/about');
        await expect(title(page, 'About').first()).toBeVisible();
        await search(page, 'Packet capture');
        await startCapture(page);
        server.feed(records('thread'));
        await expect(page.getByText('36 of 48 frames')).toBeVisible({ timeout: 10_000 });
      }
      async function search(page: Page, name: string): Promise<void> {
        await button(page, 'Search pages').click();
        await page.getByRole('combobox', { name: 'Search pages' }).fill(name);
        await page.keyboard.press('Enter');
      }
      const ways: [string, (page: Page) => Promise<void>, RegExp][] = [
        ['a link', (page) => page.locator('a[href="/ui/"]:visible').first().click(), /\/ui\/$/],
        ['the search', (page) => search(page, 'Logs'), /\/ui\/logs$/],
        [
          'Back twice',
          async (page) => {
            await page.evaluate(() => {
              history.back();
              setTimeout(() => history.back(), 30);
            });
          },
          /\/ui\/about$/,
        ],
      ];
      for (const [name, leave, address] of ways)
        test(`${name}: asks; "Stay" stays; "Leave and discard" goes there and closes the connection`, async ({
          page,
        }) => {
          await captureFromAbout(page);
          await leave(page);
          await expect(dialog(page)).toBeVisible();
          await button(page, 'Stay').click();
          await expect(dialog(page)).toBeHidden();
          await expect(page).toHaveURL(/\/ui\/capture$/);
          expect(server.active()).toBe(true);

          await leave(page);
          await button(page, 'Leave and discard').click();
          await expect(page).toHaveURL(address);
          await server.closed;
        });

      test("closing the page closes the capture's connection", async ({ page }) => {
        await captureFromAbout(page);
        await page.close();
        await server.closed;
      });
    });
  }

  test.describe('phone size', () => {
    test.use({ viewport: PHONE });

    test('list, frame, bytes and Back work', async ({ page }) => {
      await capture(page);
      await list(page).getByText('Echo (ping) request').last().click();
      await expect(page.getByRole('heading', { name: /^\d+ ICMPv6 Echo/ })).toBeFocused();
      await page.getByText(/^Internet Control Message Protocol/).click();
      await button(page, 'Bytes').click();
      await expect(page.getByRole('tab', { name: 'Bytes' })).toBeFocused();
      await expect(page.locator('mark').first()).toBeVisible();
      await page.goBack();
      await expect(list(page)).toBeFocused();
      await expect(page.getByRole('dialog')).toHaveCount(0);
      expect(server.active()).toBe(true);
    });

    test('scrolling down hides the top bar and the filters, up brings them back, and the rows stay under the finger', async ({
      page,
    }) => {
      await capture(page);
      const cdp = await page.context().newCDPSession(page);
      const touch = (type: string, y?: number) =>
        cdp.send('Input.dispatchTouchEvent', {
          type: type as 'touchStart',
          touchPoints: y === undefined ? [] : [{ x: 200, y }],
        });
      const swipe = async (from: number, to: number) => {
        await touch('touchStart', from);
        for (let i = 1; i <= 10; i++) await touch('touchMove', from + ((to - from) * i) / 10);
        // Held still, so that the list does not glide on.
        await page.waitForTimeout(150);
        await touch('touchEnd');
        await page.waitForTimeout(300);
      };
      const topOf = async (target: Locator) => (await target.boundingBox())?.y ?? Number.NaN;
      const heightOf = async (target: Locator) => (await target.boundingBox())?.height ?? 0;
      const filter = page.getByLabel('Filter');
      const bar = page.getByRole('banner');
      const before = await heightOf(list(page));

      // Up first, away from the end of the list.
      await swipe(400, 780);
      await expect(filter).toBeInViewport();
      const row = list(page).getByRole('row').nth(12);
      const text = await row.textContent();
      const same = list(page)
        .getByRole('row')
        .filter({ hasText: text ?? '' })
        .first();
      const at = await topOf(same);

      await swipe(700, 600);
      expect(await heightOf(bar)).toBe(0);
      await expect(filter).not.toBeInViewport();
      await expect(button(page, 'Stop')).toBeInViewport({ ratio: 1 });
      expect(await heightOf(list(page))).toBeGreaterThan(before + 180);
      // It moved with the finger, and not also by the room that was won.
      expect(Math.abs((await topOf(same)) - (at - 100))).toBeLessThan(25);

      const again = await topOf(same);
      await swipe(600, 660);
      await expect(filter).toBeInViewport({ ratio: 1 });
      expect(await heightOf(bar)).toBeGreaterThan(40);
      expect(await heightOf(list(page))).toBe(before);
      expect(Math.abs((await topOf(same)) - (again + 60))).toBeLessThan(25);
    });
  });

  test('keyboard only: load, start, select a frame, reach its bytes, stop, new capture', async ({
    page,
  }) => {
    /** Tab until this has the focus. */
    async function tabTo(target: Locator): Promise<void> {
      await expect(target).toBeVisible({ timeout: 25_000 });
      for (let i = 0; i < 60; i++) {
        if (await target.evaluate((el) => el === document.activeElement)) return;
        await page.keyboard.press('Tab');
      }
      throw new Error('Tab does not reach it');
    }
    await openPage(page);
    await tabTo(button(page, 'Load packet analyzer'));
    await page.keyboard.press('Enter');
    await tabTo(button(page, 'Start capture'));
    await page.keyboard.press('Enter');
    await expect(title(page, 'Live')).toBeFocused();
    server.feed(records('thread'));
    await expect(page.getByText('36 of 48 frames')).toBeVisible({ timeout: 10_000 });
    await tabTo(list(page));
    await page.keyboard.press('End');
    await page.keyboard.press('ArrowUp');
    await expect(title(page, 'Frame 47')).toBeVisible();
    await tabTo(page.getByRole('tree'));
    // The frame, its radio data, then the 802.15.4 header.
    await page.keyboard.press('ArrowDown');
    await page.keyboard.press('ArrowDown');
    await expect(page.locator('mark').first()).toBeVisible();
    await tabTo(page.getByRole('tab', { selected: true }));
    await page.keyboard.press('ArrowRight');
    await expect(page.getByRole('tab').nth(1)).toBeFocused();
    await tabTo(button(page, 'Stop capture'));
    await page.keyboard.press('Enter');
    await expect(title(page, 'Ended')).toBeFocused();
    await tabTo(button(page, 'New capture'));
    await page.keyboard.press('Enter');
    await expect(page.getByRole('dialog', { name: 'Discard these frames?' })).toBeVisible();
    await tabTo(button(page, 'Discard and continue'));
    await page.keyboard.press('Enter');
    await expect(button(page, 'Start capture')).toBeVisible();
    await expect(title(page, 'Capture')).toBeFocused();
  });

  test('whole flow: no console error', async ({ page }) => {
    const errors = consoleErrors(page);
    await capture(page);
    await row(page, 47).click();
    await button(page, 'Stop capture').click();
    await expect(title(page, 'Ended')).toBeVisible();
    await button(page, 'New capture').click();
    await button(page, 'Discard and continue').click();
    await expect(button(page, 'Start capture')).toBeVisible();
    // The page tests with one byte that the browser refuses a wrong checksum, and Chromium reports the refusal.
    expect(errors.filter((text) => !/blob:.*integrity|integrity.*blob:/s.test(text))).toEqual([]);
  });
});
