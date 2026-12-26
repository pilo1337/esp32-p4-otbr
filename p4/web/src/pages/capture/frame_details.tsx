import { useRef, useState } from 'preact/hooks';
import { captureDecode, type Selected, selectFrame } from './capture_decode';
import { captureSession } from './capture_session';
import { FrameBytes } from './frame_bytes';
import styles from './frame_details.module.css';
import { FrameFields } from './frame_fields';
import type { FieldView, FrameView } from './frame_refs';

/** The selected field of a frame. Decoded anew, a frame has other fields. */
export function useField(view: FrameView | null) {
  const [chosen, setChosen] = useState<{ view: FrameView; field: FieldView } | null>(null);
  const field = chosen !== null && chosen.view === view ? chosen.field : null;
  const choose = (next: FieldView) => {
    if (view) setChosen({ view, field: next });
  };
  return [field, choose] as const;
}

/** Why a frame has no fields, or why they will not come back. */
export function FrameState({ frame: { view, gone, failed } }: { frame: Selected }) {
  const text = gone
    ? 'This frame has left the page.'
    : failed
      ? 'This frame could not be decoded.'
      : !view && captureSession.analyzer.value === 'stopped'
        ? 'Restart the analyzer to see the fields of this frame.'
        : null;
  return text === null ? null : <p class={styles.muted}>{text}</p>;
}

/** The fields and bytes of the selected frame, side by side. */
export function FrameDetails() {
  const heading = useRef<HTMLHeadingElement>(null);
  const frame = captureDecode.selected.value;
  const view = frame?.view ?? null;
  const [field, chooseField] = useField(view);
  if (!frame)
    return captureDecode.counts.value.matched > 0 ? (
      <p class={styles.muted}>Select a frame to see its fields and bytes.</p>
    ) : null;

  return (
    <div class={styles.detail}>
      <div class={styles.column}>
        <h2 ref={heading} class={styles.title} tabIndex={-1}>
          Frame {frame.number}
        </h2>
        <FrameState frame={frame} />
        {view && (
          <FrameFields
            key={view.number}
            view={view}
            selected={field}
            onSelect={chooseField}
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
