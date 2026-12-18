#ifndef DISPLAYOBJECT_H
#define DISPLAYOBJECT_H

#include <Adafruit_GFX.h>

class DisplayObject {
  protected:
    int16_t x, y;
    int16_t width, height;
    bool isDirty = false;
    long lastDrawTime = 0;

  public:
    DisplayObject(int16_t x, int16_t y, int16_t width, int16_t height)
        : x(x), y(y), width(width), height(height) {}

    bool isFirstDraw = true;

    virtual ~DisplayObject() {}

    virtual bool shouldDraw() {
        // Only redraw every 2 seconds by default, or if it's the first draw
        return isFirstDraw || (millis() - lastDrawTime > 2000);
    }
    virtual void draw() = 0;

    // Redraws when something changed. Returns the microseconds the draw
    // took, or 0 when nothing needed a redraw.
    uint32_t tick() {
        isDirty |= shouldDraw();
        isDirty |= isFirstDraw;

        if (!isDirty) {
            return 0;
        }
        const uint32_t drawStarted = micros();
        draw();
        const uint32_t drawMicros = micros() - drawStarted;

        isFirstDraw = false;
        isDirty = false;
        lastDrawTime = millis();  // Update lastDrawTime when we actually draw
        return drawMicros != 0 ? drawMicros : 1;
    }

    // Getters
    int16_t getX() const { return x; }
    int16_t getY() const { return y; }
    int16_t getWidth() const { return width; }
    int16_t getHeight() const { return height; }
};

#endif