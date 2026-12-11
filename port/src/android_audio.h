// Android: what the HDMI output can play (Surround). SDL only knows the device's default, stereo.
#pragma once

// The most PCM channels an HDMI output says it takes (6 or 8); 0: none connected, or stereo.
int android_hdmi_channels();
