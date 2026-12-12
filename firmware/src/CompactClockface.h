#pragma once

#include <Adafruit_GFX.h>
#include <IClockface.h>
#include <Locator.h>

class CompactClockface : public IClockface
{
public:
  explicit CompactClockface(Adafruit_GFX *display) : display_(*display)
  {
    Locator::provide(display);
  }

  void setup(CWDateTime *dateTime) override
  {
    dateTime_ = dateTime;
    shownTime_ = "";
    display_.setFont(nullptr);
    display_.setTextSize(1, 2);
    display_.setTextWrap(false);
    display_.setTextColor(0xffff);
    updateTime();
  }

  void update() override
  {
    if (millis() - lastRead_ >= 500) {
      updateTime();
    }
  }

private:
  void updateTime()
  {
    lastRead_ = millis();
    const String time = dateTime_->getFormattedTime(dateTime_->is24hFormat() ? "H:i" : "h:i");
    if (time == shownTime_) {
      return;
    }

    shownTime_ = time;
    display_.fillScreen(0);
    display_.setCursor(1, 9);
    display_.print(shownTime_);
  }

  Adafruit_GFX &display_;
  CWDateTime *dateTime_ = nullptr;
  String shownTime_;
  unsigned long lastRead_ = 0;
};
