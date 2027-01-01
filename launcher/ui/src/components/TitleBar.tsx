import type { MouseEvent as ReactMouseEvent } from 'react';
import { call } from '../bridge';

/**
 * The window has no system title bar: this is a drag strip (the page's sidebar draws the brand). The browser reports it to Windows
 * through `app-region: drag`; where the runtime cannot, a mouse press asks the launcher to start the drag.
 */
export function TitleBar() {
  const startDrag = (event: ReactMouseEvent) => {
    if (event.button === 0 && (event.target as HTMLElement).closest('.no-drag') === null) void call('startDrag');
  };
  return <header className="titlebar" onMouseDown={startDrag} />;
}
