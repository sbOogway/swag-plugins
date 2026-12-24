// Faust architecture file for SwagLUFS: only the DSP class, used directly by LoudnessMeter.h
#pragma once

#include <cmath>
#include <algorithm>

#ifndef FAUSTFLOAT
#define FAUSTFLOAT double
#endif

#include "faust/dsp/dsp.h"
#include "faust/gui/meta.h"
#include "faust/gui/UI.h"

<<includeIntrinsic>>

<<includeclass>>
