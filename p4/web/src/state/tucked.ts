import { signal } from '@preact/signals';

/** Whether a page on a phone needs the room of the top bar, which is out of view then. */
export const tucked = signal(false);
