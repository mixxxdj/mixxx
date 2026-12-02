#include "util/screensaverios.h"

#import <UIKit/UIKit.h>

namespace muxxx {

void setIdleTimerDisabled(bool disabled) {
    [[UIApplication sharedApplication] setIdleTimerDisabled:disabled];
}

}; // namespace muxxx
