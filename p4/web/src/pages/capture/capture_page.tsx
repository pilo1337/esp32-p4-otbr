import { useEffect, useState } from 'preact/hooks';
import { monotonicMs } from '../../lib/clock';
import { lastAnswerAt, status } from '../../state/board';
import { operation } from '../../state/operation';
import { Button } from '../../ui/button';
import { MessageLine } from '../../ui/message_line';
import { Panel } from '../../ui/panel';
import { Row } from '../../ui/row';
import styles from './capture_page.module.css';
import { captureSession, stopCapture } from './capture_session';
import { LeaveDialog } from './leave_dialog';
import { activeView, threadNotice } from './logic';
import { type Choice, FIRST_CHOICE, SetupView } from './setup_view';

/** Seconds since the store's last answer, ticking each second while a capture runs. */
function useSinceAnswer(running: boolean): number {
  const [now, setNow] = useState(() => monotonicMs());
  useEffect(() => {
    if (!running) return;
    setNow(monotonicMs());
    const t = setInterval(() => setNow(monotonicMs()), 1000);
    return () => clearInterval(t);
  }, [running]);
  const at = lastAnswerAt.value;
  return at === null ? 0 : Math.max(0, (now - at) / 1000);
}

/** Packet capture: the 802.15.4 frames on one channel, on this page, in a file or in Wireshark. */
export function CapturePage() {
  const s = status.value;
  const sn = s?.sniffer;
  const running = !!sn?.active;
  const [choice, setChoice] = useState<Choice>(FIRST_CHOICE);
  const since = useSinceAnswer(running);
  const notice = threadNotice(s);
  const line = captureSession.line.value;
  const active = running && sn ? activeView(sn, since) : null;

  return (
    <div class={styles.page}>
      <LeaveDialog />
      <h1 class={styles.title}>Packet capture</h1>
      <p class={styles.lead}>
        Watch the 802.15.4 frames on one channel, or save them for Wireshark.
      </p>
      {notice && (
        <p class={styles.warn}>
          {notice.text} <a href={notice.href}>{notice.label}</a>
        </p>
      )}

      {active ? (
        <Panel title={active.title}>
          <span class={styles.bar} aria-hidden="true">
            <span class={styles.fill} style={{ width: `${active.pct}%` }} />
          </span>
          <Row label="Time left" value={active.left} />
          <Row label="Frames" value={active.frames} />
          <Row label="Dropped" value={active.drops} />
          <Button disabled={operation.value !== null} onClick={() => void stopCapture()}>
            Stop capture
          </Button>
        </Panel>
      ) : (
        <SetupView
          choice={choice}
          onChoice={(change) => setChoice((before) => ({ ...before, ...change }))}
        />
      )}
      <div data-testid="capture-message">
        <MessageLine text={line?.text ?? ''} tone={line?.error ? 'error' : 'plain'} />
      </div>
    </div>
  );
}
