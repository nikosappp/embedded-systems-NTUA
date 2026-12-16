#include "network.h"
#include "weight_definitions.h"
#include "tanh_lut.h"

// ---------------------------------------------------------------------------
// Baseline (un-optimized) generator. Only the HLS pragmas inside
// forward_propagation() should be changed during the design-space
// exploration. The INTERFACE pragmas define the hardware/software contract
// that the standalone application and the PYNQ notebook rely on:
//   - s_axilite "control": ap_ctrl_hs start/done + the 64-bit addresses of x, y
//   - m_axi gmem: the IP reads x and writes y directly in PS DDR
// Keep them unchanged, otherwise software execution might crash :)
// ---------------------------------------------------------------------------

static l_quantized_type relu_hw(l_quantized_type res)
{
	if (res < 0)
		return 0;
	return res;
}

static l_quantized_type tanh_hw(l_quantized_type res)
{
	if (res >= 2)
		return 1;
	else if (res < -2)
		return -1;
	else
	{
		ap_int<BITS + 2> i = res.range();   // keep the bits that index the LUT
		return tanh_vals[(BITS_EXP / 2) + i.to_int()];
	}
}

void forward_propagation(const float x[N1], float y[M3])
{
#pragma HLS INTERFACE mode=m_axi     port=x offset=slave bundle=gmem depth=392
#pragma HLS INTERFACE mode=m_axi     port=y offset=slave bundle=gmem depth=392
#pragma HLS INTERFACE mode=s_axilite port=x      bundle=control
#pragma HLS INTERFACE mode=s_axilite port=y      bundle=control
#pragma HLS INTERFACE mode=s_axilite port=return bundle=control

#pragma HLS ARRAY_PARTITION variable=W1 type=cyclic factor=4 dim=1
#pragma HLS ARRAY_PARTITION variable=W1 type=complete dim=2
#pragma HLS ARRAY_PARTITION variable=W2 type=complete dim=1
#pragma HLS ARRAY_PARTITION variable=W3 type=complete dim=1
#pragma HLS ARRAY_PARTITION variable=W3 type=cyclic factor=2 dim=2

	quantized_type   xbuf[N1];
	l_quantized_type layer_1_out[M1];
	l_quantized_type layer_2_out[M2];
#pragma HLS ARRAY_PARTITION variable=xbuf type=cyclic factor=4
#pragma HLS ARRAY_PARTITION variable=layer_1_out type=complete
#pragma HLS ARRAY_PARTITION variable=layer_2_out type=complete

	read_input:
	for (int i = 0; i < N1; i++) {
#pragma HLS PIPELINE II=1
#pragma HLS UNROLL factor=4
		xbuf[i] = x[i];
	}

	layer_1:
	for (int i = 0; i < N1; i++) {
#pragma HLS PIPELINE II=1
#pragma HLS UNROLL factor=4
		for (int j = 0; j < M1; j++) {
			l_quantized_type last = (i == 0) ? (l_quantized_type)0 : layer_1_out[j];
			quantized_type term = xbuf[i] * W1[i][j];
			layer_1_out[j] = last + term;
		}
	}

	layer_1_act:
	for (int i = 0; i < M1; i++) {
#pragma HLS PIPELINE II=1
		layer_1_out[i] = relu_hw(layer_1_out[i]);
	}

	layer_2:
	for (int i = 0; i < M2; i++) {
#pragma HLS PIPELINE II=1
		l_quantized_type result = 0;
		for (int j = 0; j < N2; j++) {
			l_quantized_type term = layer_1_out[j] * W2[j][i];
			result += term;
		}
		layer_2_out[i] = relu_hw(result);
	}

	layer_3:
	for (int i = 0; i < M3; i++) {
#pragma HLS PIPELINE II=1
#pragma HLS UNROLL factor=2
		l_quantized_type result = 0;
		for (int j = 0; j < N3; j++) {
			l_quantized_type term = layer_2_out[j] * W3[j][i];
			result += term;
		}
		y[i] = tanh_hw(result).to_float();
	}
}