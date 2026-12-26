// biome-ignore-all lint/a11y/useSemanticElements: a table cannot place its rows by hand
// biome-ignore-all lint/a11y/useFocusableInteractive: the grid keeps the focus and names its active row
import { useId, useLayoutEffect, useRef, useState } from 'preact/hooks';
import {
  captureDecode,
  type ListRow,
  selectFrame,
  selectNeighbour,
  setFollowing,
  showRows,
} from './capture_decode';
import styles from './frame_list.module.css';

/** Pixels. Rows are placed by it, so the style sheet must not let them grow. */
const ROW = 34;
/** Rows drawn above and below those in view. */
const AROUND = 10;
const COLUMNS = ['No.', 'Time', 'Source', 'Destination', 'Protocol', 'RSSI', 'Info'];
const LEFT_OUT = 'Left out of decoding';

function FrameRow({ id, row, index, chosen }: FrameRowProps) {
  const { number, time, source, destination, protocol, rssi, info, withheld } = row;
  const cells = [number, time.toFixed(3), source, destination, protocol, rssi.replace(/ dBm$/, '')];
  return (
    // biome-ignore lint/a11y/useKeyWithClickEvents: the grid takes the keys
    <div
      id={id}
      class={styles.row}
      role="row"
      aria-rowindex={index + 2}
      aria-selected={chosen}
      style={{ top: `${index * ROW}px` }}
      onClick={() => selectFrame(number)}
    >
      {cells.map((text, i) => (
        <span key={COLUMNS[i]} role="gridcell">
          {text}
        </span>
      ))}
      <span role="gridcell" class={withheld ? styles.leftOut : undefined}>
        {withheld ? LEFT_OUT : info}
      </span>
    </div>
  );
}
type FrameRowProps = { id: string; row: ListRow; index: number; chosen: boolean };

/**
 * The matching frames. It scrolls as long as all of them but holds only the rows around those in view, which it asks
 * the analyzer for. While it follows it stays at the end; else the rows in view keep their place whatever comes or goes.
 */
export function FrameList({ compact }: { compact: boolean }) {
  const id = useId();
  const box = useRef<HTMLDivElement>(null);
  const [height, setHeight] = useState(0);
  const { rows, counts, selected, following } = captureDecode;
  const { from, items, moved } = rows.value;
  const { matched } = counts.value;
  const chosen = selected.value;
  const follow = following.value;

  const inHeight = Math.max(0, height - ROW);
  const fitting = Math.max(1, Math.floor(inHeight / ROW));
  const count = Math.ceil(inHeight / ROW) + 2 * AROUND;

  /** Where this list itself scrolled to: any other place is a person's doing. */
  const own = useRef(0);
  const movedBefore = useRef(moved);
  /** The selected frame that was brought into view. */
  const brought = useRef<number | null>(null);
  // Taken while rendering: fewer rows can make the browser scroll before the effect runs.
  const top = box.current?.scrollTop ?? 0;

  /** Asks for the rows in view when they are not there. */
  const fill = (at: number) => {
    const first = Math.floor(at / ROW);
    const last = Math.min(matched, Math.ceil((at + inHeight) / ROW));
    if (first < from || last > from + items.length) showRows(Math.max(0, first - AROUND), count);
  };
  /** A person has scrolled. */
  const scrolled = () => {
    const el = box.current;
    if (!el || Math.abs(el.scrollTop - own.current) < 1) return;
    own.current = el.scrollTop;
    const atEnd = el.scrollTop + el.clientHeight >= el.scrollHeight - ROW / 2;
    setFollowing(atEnd);
    if (!atEnd) fill(el.scrollTop);
  };

  useLayoutEffect(() => {
    const el = box.current;
    if (!el) return;
    const measure = () => setHeight(el.clientHeight);
    measure();
    const observer = new ResizeObserver(measure);
    observer.observe(el);
    return () => observer.disconnect();
  }, []);

  useLayoutEffect(() => {
    if (height > 0) showRows(from, count);
  }, [count]);

  useLayoutEffect(() => {
    const el = box.current;
    if (!el) return;
    const shifted = moved - movedBefore.current;
    movedBefore.current = moved;
    const byPerson = Math.abs(top - own.current) >= 1;
    if (!follow || byPerson) {
      if (shifted !== 0) el.scrollTop = top + shifted * ROW;
    } else {
      el.scrollTop = el.scrollHeight;
    }
    if (!chosen) brought.current = null;
    else if (chosen.index !== null && brought.current !== chosen.number) {
      brought.current = chosen.number;
      const start = chosen.index * ROW;
      if (start < el.scrollTop) el.scrollTop = start;
      else if (start + ROW > el.scrollTop + inHeight) el.scrollTop = start + ROW - inHeight;
    }
    // A person's scrolling still has its event to come.
    if (byPerson && follow) return;
    own.current = el.scrollTop;
    if (!follow) fill(el.scrollTop);
  }, [rows.value, matched, chosen, follow, height]);

  const onKeyDown = (e: KeyboardEvent) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const steps: Record<string, number> = {
      ArrowUp: -1,
      ArrowDown: 1,
      PageUp: -fitting,
      PageDown: fitting,
      Home: -Infinity,
      End: Infinity,
    };
    const by = steps[e.key];
    if (by === undefined) return;
    e.preventDefault();
    if (!chosen) {
      const first = items[Math.max(0, Math.ceil((box.current?.scrollTop ?? 0) / ROW) - from)];
      if (!first) return;
      selectFrame(first.number);
      if (Number.isFinite(by)) return;
    }
    selectNeighbour(by);
  };

  const rowId = (number: number) => `${id}-${number}`;
  const active = chosen && items.some((row) => row.number === chosen.number);
  return (
    <div
      ref={box}
      class={`${styles.list} ${compact ? styles.compact : ''}`}
      role="grid"
      aria-label="Frames"
      aria-readonly="true"
      aria-rowcount={matched + 1}
      aria-activedescendant={active ? rowId(chosen.number) : undefined}
      tabIndex={0}
      onScroll={scrolled}
      onKeyDown={onKeyDown}
    >
      <div class={styles.head} role="row" aria-rowindex={1} style={{ height: `${ROW}px` }}>
        {COLUMNS.map((name) => (
          <span key={name} role="columnheader">
            {name}
          </span>
        ))}
      </div>
      <div class={styles.body} role="rowgroup" style={{ height: `${matched * ROW}px` }}>
        {items.map((row, i) => (
          <FrameRow
            key={row.number}
            id={rowId(row.number)}
            row={row}
            index={from + i}
            chosen={row.number === chosen?.number}
          />
        ))}
      </div>
    </div>
  );
}
