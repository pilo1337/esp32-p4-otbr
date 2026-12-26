import { useId, useRef, useState } from 'preact/hooks';
import styles from './frame_bytes.module.css';
import type { FieldView, FrameView } from './frame_refs';

/** Wireshark's name of the first view tells only the length. */
const nameOf = (name: string, index: number) =>
  index === 0 ? 'Raw' : name.replace(/ \(\d+ bytes?\)$/, '');

const hex = (value: number, digits: number) => value.toString(16).padStart(digits, '0');

/** The bytes from `start` to `end` of a row, with a wider gap after each eight. */
function text(row: Uint8Array, start: number, end: number): string {
  let out = '';
  for (let i = start; i < end; i++) {
    if (i > start) out += i % 8 === 0 ? '  ' : ' ';
    out += hex(row[i] ?? 0, 2);
  }
  return out;
}
const gap = (at: number) => (at % 8 === 0 ? '  ' : ' ');

function BytesRow({ row, offset, from, to }: BytesRowProps) {
  const start = Math.max(0, Math.min(row.length, from - offset));
  const end = Math.max(start, Math.min(row.length, to - offset));
  const marked = end > start;
  return (
    <div data-line>
      <span class={styles.offset}>{hex(offset, 4)}</span>
      {'  '}
      {marked ? (
        <>
          {text(row, 0, start)}
          {start > 0 && gap(start)}
          <mark class={styles.mark}>{text(row, start, end)}</mark>
          {end < row.length && gap(end)}
          {text(row, end, row.length)}
        </>
      ) : (
        text(row, 0, row.length)
      )}
    </div>
  );
}
type BytesRowProps = { row: Uint8Array; offset: number; from: number; to: number };

type FrameBytesProps = { view: FrameView; selected: FieldView | null; perRow: 8 | 16 };

/** The bytes of one frame, a tab for each view Wireshark gives of them, with those of the selected field marked. */
export function FrameBytes({ view, selected, perRow }: FrameBytesProps) {
  const id = useId();
  const tabs = useRef<HTMLDivElement>(null);
  /** The open tab, and the field it was opened for. */
  const shown = useRef<{ field: FieldView | null; index: number }>({ field: null, index: 0 });
  const [, redraw] = useState({});

  if (shown.current.field !== selected) {
    const index = selected && selected.length > 0 ? selected.view : shown.current.index;
    shown.current = { field: selected, index };
  }
  const count = view.views.length;
  const index = Math.min(shown.current.index, count - 1);
  const bytes = view.views[index]?.bytes ?? new Uint8Array();
  const marks = selected !== null && selected.view === index;
  const from = marks ? selected.start : 0;
  const to = marks ? selected.start + selected.length : 0;

  const choose = (next: number) => {
    shown.current = { field: selected, index: next };
    redraw({});
  };
  const onKeyDown = (e: KeyboardEvent) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const places: Record<string, number> = {
      ArrowLeft: (index + count - 1) % count,
      ArrowRight: (index + 1) % count,
      Home: 0,
      End: count - 1,
    };
    const next = places[e.key];
    if (next === undefined) return;
    e.preventDefault();
    choose(next);
    tabs.current?.querySelectorAll<HTMLElement>('[role="tab"]')[next]?.focus();
  };

  return (
    <div class={styles.bytes}>
      <div
        ref={tabs}
        class={styles.tabs}
        role="tablist"
        aria-label="Byte views"
        onKeyDown={onKeyDown}
      >
        {view.views.map(({ name }, i) => (
          <button
            // Two views can have one name.
            key={i}
            id={`${id}-tab-${i}`}
            type="button"
            class={styles.tab}
            role="tab"
            aria-selected={i === index}
            aria-controls={`${id}-panel`}
            tabIndex={i === index ? 0 : -1}
            onClick={() => choose(i)}
          >
            {nameOf(name, i)}
          </button>
        ))}
      </div>
      <div
        id={`${id}-panel`}
        class={styles.panel}
        role="tabpanel"
        aria-labelledby={`${id}-tab-${index}`}
      >
        {Array.from({ length: Math.ceil(bytes.length / perRow) }, (_, i) => i * perRow).map(
          (offset) => (
            <BytesRow
              key={offset}
              row={bytes.subarray(offset, offset + perRow)}
              offset={offset}
              from={from}
              to={to}
            />
          ),
        )}
      </div>
    </div>
  );
}
