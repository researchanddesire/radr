# Components

What the remote's pages share.

## Pages: `src/ui`

Every page is drawn by `src/ui`. A page that shows for a moment and never
changes is a function (`ui/textPage.h`, `ui/pairingPage.h`). One that follows a
knob or a device has two parts:

- a **look**, a plain struct with everything the page shows
  (`ui/playLook.h`, `ui/menuPage.h`). The caller fills it in from the device
  and the buttons on every pass;
- a **page** that paints a look (`ui/playPage.h`). It remembers what it drew
  last and paints only what looks different, so a pass without a change draws
  nothing.

```cpp
ui::PlayPage page;  // a new one for a page that was cleared
while (open) {
    const ui::PlayLook look = device->playLook();
    if (!page.shows(look) && xSemaphoreTake(displayMutex, wait) == pdTRUE) {
        page.paint(tft, look);
        xSemaphoreGive(displayMutex);
    }
    vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
}
```

The page only reads the device's settings. The device alone writes them, as it
sends them: a page that put the knob's value into a setting made the setter
believe the value had been sent already (rad-app#3554).

Nothing in `src/ui` touches the hardware, a task or the heap, so the native
test `test_screens` draws every page on a computer, checks that its text fits
and can be read, and compares a page that was painted over with a fresh one.
Add a new page there. `python3 software/scripts/screens.py` saves the pictures.

## Status icons

`AnimatedIcons.h` draws the status icons in the middle of the top edge, on
every page, from the pictures in `Icons.h`.
