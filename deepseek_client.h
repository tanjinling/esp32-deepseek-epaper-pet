#pragma once
#include <Arduino.h>
#include "pet_state.h"

bool askDeepSeek(const PetState &state,
                 const String &eventType,
                 const String &userMessage,
                 String &outReply,
                 PetEmotion &outEmotion,
                 String &outError);
