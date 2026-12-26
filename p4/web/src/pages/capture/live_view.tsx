import type { ComponentChildren } from 'preact';
import { useEffect, useLayoutEffect, useRef, useState } from 'preact/hooks';
import { monotonicMs } from '../../lib/clock';
import { formatRemaining } from '../../lib/format';
import { status } from '../../state/board';
import { Button } from '../../ui/button';
import { Chip } from '../../ui/chip';
import { MessageLine } from '../../ui/message_line';
import { captureDecode, clearFilters, selectFrame, showNotDecrypted } from './capture_decode';
import { CaptureEnd } from './capture_end';
import { captureSession, restartAnalyzer, savePcap, stopCapture } from './capture_session';
import { FilterBar } from './filter_bar';
import { FrameBytes } from './frame_bytes';
import { FrameFields } from './frame_fields';
import { FrameList } from './frame_list';
import type { FieldView, FrameView } from './frame_refs';
import { DEFAULT_LIMITS } from './frame_window';
import { KeysDialog, openKeys } from './keys_dialog';
import styles from './live_view.module.css';
import { frames, number } from './texts';

/** The channel of the capture. The board knows it when it was left to the board. */
const channelText = () =>
  captureSession.channel.value || String(status.value?.sniffer?.channel ?? '');

function TimeLeft() {
  const [now, setNow] = useState(() => monotonicMs());
  useEffect(() => {
    const timer = setInterval(() => setNow(monotonicMs()), 1000);
    return () => clearInterval(timer);
  }, []);
  const { startedAt, duration } = captureSession;
  const passed = Math.max(0, now - (startedAt.value ?? now)) / 1000;
  return <>{formatRemaining(duration.value - passed)}</>;
}

function Fact({ label, children }: { label: string; children: ComponentChildren }) {
  return (
    <div>
      <dt>{label}</dt>
      <dd>{children}</dd>
    </div>
  );
}

/** The running capture: what it does, and the way to stop it. */
function CaptureStatus() {
  const [stopping, setStopping] = useState(false);
  const stopped = captureSession.analyzer.value === 'stopped';
  return (
    <div class={styles.status}>
      <h2 class={styles.state} tabIndex={-1} data-status>
        <Chip tone={stopped ? 'warn' : 'ok'}>{stopped ? 'Capturing, not decoding' : 'Live'}</Chip>
      </h2>
      <dl class={styles.facts}>
        <Fact label="Channel">{channelText()}</Fact>
        <Fact label="Time left">
          <TimeLeft />
        </Fact>
        <Fact label="Frames">{number(captureDecode.counts.value.received)}</Fact>
        <Fact label="Dropped">{number(captureSession.drops.value)}</Fact>
      </dl>
      <div class={styles.actions}>
        {!stopped && <Button onClick={savePcap}>Save .pcap</Button>}
        <Button
          variant={stopped ? 'plain' : 'primary'}
          aria-disabled={stopping}
          onClick={() => {
            if (stopping) return;
            setStopping(true);
            void stopCapture().finally(() => setStopping(false));
          }}
        >
          {stopping ? 'Stopping…' : 'Stop capture'}
        </Button>
      </div>
    </div>
  );
}

/** The analyzer stopped: what that means for the frames, and the way to start it again. */
function AnalyzerStopped() {
  const { stopped, phase } = captureSession;
  const running = phase.value === 'capturing';
  const silent = stopped.value?.cause === 'silent';
  return (
    <section class={styles.stopped} aria-label="Packet analyzer" data-analyzer>
      <div class={styles.stoppedHead}>
        <h2 class={styles.title} tabIndex={-1}>
          The packet analyzer stopped
        </h2>
        <Chip tone="bad">Not decoding</Chip>
      </div>
      {running ? (
        <p>
          {silent ? 'It stopped answering.' : 'It could not handle one of the frames.'}{' '}
          <strong>The capture is still running, and this page keeps the frames it receives.</strong>
        </p>
      ) : (
        <p>
          It could not go on decoding. The capture has ended, and this page still has its frames.
        </p>
      )}
      <p>
        Restarting takes a few seconds and decodes everything again. If it stops again, save the
        frames and open them in Wireshark.
      </p>
      <div class={styles.buttons}>
        <Button variant="primary" onClick={() => void restartAnalyzer()}>
          Restart analyzer
        </Button>
        {running && <Button onClick={savePcap}>Save .pcap</Button>}
      </div>
      <details class={styles.details}>
        <summary>Details</summary>
        <pre>{stopped.value?.reason}</pre>
      </details>
    </section>
  );
}

/** What a person must know to read the list: frames that are missing, unread or not decoded yet. */
function Notes({ again }: { again: boolean }) {
  const { received, gone, undecoded, withheld, notDecrypted } = captureDecode.counts.value;
  const drops = captureSession.drops.value;
  const stopped = captureSession.analyzer.value === 'stopped';
  const last = received - undecoded;
  const one = undecoded === 1;
  return (
    <>
      {again && (
        <p class={styles.muted} tabIndex={-1} data-analyzer>
          Decoding the frames again.
          {captureSession.phase.value === 'capturing' && ' The capture goes on.'}
        </p>
      )}
      {stopped && undecoded > 0 && (
        <p class={styles.muted}>
          {last > gone
            ? `The list ends at frame ${number(last)}. The ${frames(undecoded)} after it ${one ? 'is' : 'are'} kept but not decoded yet.`
            : `The ${frames(undecoded)} on this page ${one ? 'is' : 'are'} kept but not decoded yet.`}
        </p>
      )}
      {gone > 0 && (
        <p class={styles.info}>
          {`${number(gone)} older ${gone === 1 ? 'frame has' : 'frames have'} left this page and cannot be brought back. It keeps at least the newest ${number(DEFAULT_LIMITS.keep)}, and "Save .pcap" saves only those. To keep every frame next time, choose "In a file".`}
        </p>
      )}
      {drops > 0 && (
        <p class={styles.info}>
          {`${frames(drops)} ${drops === 1 ? 'was' : 'were'} dropped, so the list has gaps.`}
        </p>
      )}
      {!stopped && withheld > 0 && (
        <p class={styles.info}>
          {`${frames(withheld)} stopped the analyzer and ${withheld === 1 ? 'is' : 'are'} not decoded. "Save .pcap" has ${withheld === 1 ? 'it' : 'them'}.`}
        </p>
      )}
      {!stopped && notDecrypted > 0 && (
        <div class={styles.unread}>
          <p>
            {notDecrypted === 1
              ? '1 frame could not be decrypted: its key is missing, or its sender is not known yet.'
              : `${frames(notDecrypted)} could not be decrypted: their key is missing, or their sender is not known yet.`}
          </p>
          <Button onClick={showNotDecrypted}>Show them</Button>
          <Button onClick={openKeys}>Keys</Button>
        </div>
      )}
    </>
  );
}

/** The list, and in its place the reason why it is empty. */
function Frames() {
  const box = useRef<HTMLDivElement>(null);
  const { received, held, matched, undecoded } = captureDecode.counts.value;
  const stopped = captureSession.analyzer.value === 'stopped';
  const nothing = !stopped && matched === 0 && held > 0 && undecoded < held;
  return (
    <div ref={box} class={`${styles.frames} ${stopped ? styles.muted : ''}`}>
      <FrameList compact={false} />
      {received === 0 && captureSession.phase.value === 'capturing' && (
        <p class={styles.empty}>
          {`No frames yet on channel ${channelText()}. Frames appear here as devices send them.`}
        </p>
      )}
      {nothing && (
        <div class={styles.empty}>
          <p>
            {held === 1
              ? 'The 1 frame does not match the filters.'
              : `None of the ${frames(held)} match the filters.`}
          </p>
          <Button
            onClick={() => {
              // This button goes away.
              box.current?.querySelector<HTMLElement>('[role="grid"]')?.focus();
              clearFilters();
            }}
          >
            Clear filters
          </Button>
        </div>
      )}
    </div>
  );
}

/** The fields and bytes of the selected frame. */
function FrameDetails() {
  const heading = useRef<HTMLHeadingElement>(null);
  const [chosen, setChosen] = useState<{ view: FrameView; field: FieldView } | null>(null);
  const frame = captureDecode.selected.value;
  if (!frame)
    return captureDecode.counts.value.matched > 0 ? (
      <p class={styles.muted}>Select a frame to see its fields and bytes.</p>
    ) : null;

  const { view, gone, failed } = frame;
  const field = chosen !== null && chosen.view === view ? chosen.field : null;
  const waits = !view && !gone && !failed && captureSession.analyzer.value === 'stopped';
  return (
    <div class={styles.detail}>
      <div class={styles.column}>
        <h2 ref={heading} class={styles.title} tabIndex={-1}>
          Frame {frame.number}
        </h2>
        {gone && <p class={styles.muted}>This frame has left the page.</p>}
        {failed && <p class={styles.muted}>This frame could not be decoded.</p>}
        {waits && <p class={styles.muted}>Restart the analyzer to see the fields of this frame.</p>}
        {view && (
          <FrameFields
            key={view.number}
            view={view}
            selected={field}
            onSelect={(next) => setChosen({ view, field: next })}
            onReference={(other) => {
              // The tree of this frame goes away.
              heading.current?.focus();
              selectFrame(other);
            }}
          />
        )}
      </div>
      {view && (
        <div class={styles.column}>
          <h2 class={styles.title}>Bytes</h2>
          <FrameBytes key={view.number} view={view} selected={field} perRow={16} />
        </div>
      )}
    </div>
  );
}

/** A capture on this page, while it runs and after it: its status, its frames, and one of them in detail. */
export function LiveView() {
  const box = useRef<HTMLDivElement>(null);
  const { phase, analyzer, line } = captureSession;
  const running = phase.value === 'capturing';
  const stopped = analyzer.value === 'stopped';
  const { received } = captureDecode.counts.value;
  const again =
    !stopped && received > 0 && (captureDecode.reopening.value || analyzer.value === 'restarting');
  const about = stopped ? 'stopped' : again ? 'again' : 'fine';

  const find = (selector: string) => box.current?.querySelector<HTMLElement>(selector);
  const hasFocus = (element: Element | null | undefined) =>
    element?.contains(document.activeElement) ?? false;
  // Taken while rendering: what goes away takes the focus with it.
  const onAnalyzer = hasFocus(find('[data-analyzer]')) || hasFocus(find('[data-filters]'));
  const onStatus = hasFocus(find('[data-status]')?.parentElement);

  useLayoutEffect(() => find('[data-status]')?.focus(), []);
  useLayoutEffect(() => {
    if (!running && onStatus) find('[data-status]')?.focus();
  }, [running]);
  useLayoutEffect(() => {
    if (!onAnalyzer || hasFocus(box.current)) return;
    const next = find('[data-analyzer]') ?? find('[data-status]');
    (next?.querySelector('h2') ?? next)?.focus();
  }, [about]);

  return (
    <div ref={box} class={styles.live}>
      {stopped && <AnalyzerStopped />}
      <section class={styles.panel} aria-label="Frames">
        {running ? <CaptureStatus /> : <CaptureEnd />}
        <MessageLine text={line.value?.text ?? ''} tone={line.value?.error ? 'error' : 'plain'} />
        <Notes again={again} />
        {(running || received > 0) && (
          <>
            {!stopped && (
              <div data-filters>
                <FilterBar compact={false} />
              </div>
            )}
            <Frames />
            <FrameDetails />
          </>
        )}
      </section>
      <KeysDialog />
    </div>
  );
}
