// calcDist.h -- Lab 5 (KNN movie recommender)
// Vitis Unified IDE 2026.2 HLS component flow, part xczu3eg-sfvc784-2-e (AUP-ZU3).
#pragma once

#define MOVIES_NUM 1024
#define USERS_NUM  32
#define ITERATIONS 1024   // used only by the on-board / host timing loop
#define MOVIE_ID   0

// ---- Exercise 2: fixed-point datapath --------------------------------------

#include <ap_fixed.h>

#define INT_BITS 10
#define DEC_BITS 2
typedef ap_ufixed<INT_BITS + DEC_BITS, INT_BITS, AP_RND> DTYPE1;


void calcDistancesHW(float *data_hw, float *dists_hw);
