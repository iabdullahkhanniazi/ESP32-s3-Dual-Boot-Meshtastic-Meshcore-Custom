#pragma once
#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/radiolib/CustomSX1276Wrapper.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/SensorManager.h>
#include <TouchDua.h>
#include <UITask.h>

extern TouchDuaBoard board;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern SensorManager sensors;
extern DISPLAY_CLASS display;
extern MomentaryButton user_btn;
extern UITask ui_task;

bool radio_init();
mesh::LocalIdentity radio_new_identity();
