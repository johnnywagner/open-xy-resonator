.file "kern.cpp";
.text;
	.align 4
.global __Z11phasor_fullP4ModePKiiPi;
.type __Z11phasor_fullP4ModePKiiPi, STT_FUNC;
__Z11phasor_fullP4ModePKiiPi:
.LFB1:
	[--sp] = ( r7:4, p5:3 );

.LCFI0:
	P5 = R0;
	I0 = R2;
	LINK 0;
.LCFI1:
	P0 = R1;
	P1 = [FP+48];
	P3 = [P5+12];
	R0 = [P5+8];
	R6 = [P5+16];
	R6 = R6 - R0;
	P4 = [P5+24];
	R6 >>>= 6;
	I1 = R0;
	I2 = R6;
	R0 = P3;
	R6 = [P5+20];
	R6 = R6 - R0;
	R6 >>>= 6;
	I3 = R6;
	R2 = P4;
	R6 = [P5+28];
	R6 = R6 - R2;
	R6 >>>= 6;
	B0 = R6;
	R7 = [P5];
	R3 = [P5+4];
	R0 = P4;
	R6 = P3;
	R1 = I1;
	P2 = 64 (X);
	LSETUP (.L2, .L5) LC1 = P2;
.L2:
	R2 = I2;
	R1 = R1 + R2;
	R2 = I3;
	R6 = R6 + R2;
	R2 = B0;
	R0 = R0 + R2;
// 3 "kern.cpp" 1
	R2 = R6 * R3 (T);
// 0 "" 2
	B1 = R2;
// 3 "kern.cpp" 1
	R4 = R1 * R7 (T);
// 0 "" 2
	R5 = [P0++];
	R2 = I0;
// 3 "kern.cpp" 1
	R7 = R6 * R7 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R5 = R2 * R5 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R3 = R1 * R3 (T);
// 0 "" 2
	R2 = B1;
	R3 = R3 + R7;
	R7 = [P1];
	R4 = R4 - R2;
// 3 "kern.cpp" 1
	R2 = R0 * R3 (T);
// 0 "" 2
	R7 = R7 + R2;
	[P1++] = R7;
.L5:
	R7 = R4 + R5;
	R0 = I2;
	R1 = I1;
	R0 <<= 6;
	R0 = R1 + R0;
	[P5+8] = R0;
	R0 = I3;
	R2 = P3;
	R0 <<= 6;
	R0 = R2 + R0;
	[P5+12] = R0;
	R0 = B0;
	R1 = P4;
	R0 <<= 6;
	R0 = R1 + R0;
	UNLINK;
	[P5] = R7;
	[P5+4] = R3;
	[P5+24] = R0;
	( r7:4, p5:3 ) = [sp++];

	rts;
.LFE1:
	.size	__Z11phasor_fullP4ModePKiiPi, .-__Z11phasor_fullP4ModePKiiPi
	.align 4
.global __Z12phasor_blockP4ModePi;
.type __Z12phasor_blockP4ModePi, STT_FUNC;
__Z12phasor_blockP4ModePi:
.LFB2:
	[--sp] = ( r7:4, p5:4 );

.LCFI2:
	P5 = R0;
	P2 = R1;
	LINK 0;
.LCFI3:
	P1 = 64 (X);
	P4 = [P5+24];
	R5 = [P5+28];
	R6 = [P5+16];
	R7 = [P5+20];
	R0 = P4;
	R5 = R5 - R0;
	R5 >>>= 6;
	R3 = [P5];
	R2 = [P5+4];
	P0 = R5;
	R1 = P4;
	LSETUP (.L7, .L9) LC1 = P1;
.L7:
	R0 = P0;
// 3 "kern.cpp" 1
	R4 = R6 * R3 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R5 = R7 * R2 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R3 = R7 * R3 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R6 * R2 (T);
// 0 "" 2
	R2 = R2 + R3;
	R3 = [P2];
	R1 = R1 + R0;
// 3 "kern.cpp" 1
	R0 = R1 * R2 (T);
// 0 "" 2
	R3 = R3 + R0;
	[P2++] = R3;
.L9:
	R3 = R4 - R5;
	R1 = P0;
	R0 = P4;
	R1 <<= 6;
	R1 = R0 + R1;
	UNLINK;
	[P5] = R3;
	[P5+4] = R2;
	[P5+24] = R1;
	( r7:4, p5:4 ) = [sp++];

	rts;
.LFE2:
	.size	__Z12phasor_blockP4ModePi, .-__Z12phasor_blockP4ModePi
	.align 4
.global __Z8magic_inP2MCPKiiPi;
.type __Z8magic_inP2MCPKiiPi, STT_FUNC;
__Z8magic_inP2MCPKiiPi:
.LFB3:
	[--sp] = ( r7:4, p5:4 );

.LCFI4:
	P5 = R0;
	LINK 0;
.LCFI5:
	P0 = R1;
	P1 = [FP+44];
	P2 = 64 (X);
	P4 = [P5+16];
	R6 = [P5+20];
	R3 = [P5];
	R7 = [P5+4];
	R0 = P4;
	R6 = R6 - R0;
	R4 = R6 >>> 6 ||
	R5 = [P5+8] ||
	nop;
	R6 = P4;
	LSETUP (.L11, .L13) LC1 = P2;
.L11:
// 3 "kern.cpp" 1
	R1 = R5 * R7 (T);
// 0 "" 2
	R0 = [P1];
	R3 = R3 - R1;
	R1 = [P0++];
// 3 "kern.cpp" 1
	R1 = R2 * R1 (T);
// 0 "" 2
	R3 = R3 + R1;
// 3 "kern.cpp" 1
	R1 = R5 * R3 (T);
// 0 "" 2
	R7 = R7 + R1;
// 3 "kern.cpp" 1
	R1 = R6 * R7 (T);
// 0 "" 2
	R1 = R0 + R1;
	[P1++] = R1;
.L13:
	R6 = R6 + R4;
	R0 = P4;
	R4 <<= 6;
	R4 = R0 + R4;
	UNLINK;
	R1 = [P5+12];
	[P5+16] = R4;
// 3 "kern.cpp" 1
	R7 = R7 * R1 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R3 = R3 * R1 (T);
// 0 "" 2
	[P5+4] = R7;
	[P5] = R3;
	( r7:4, p5:4 ) = [sp++];

	rts;
.LFE3:
	.size	__Z8magic_inP2MCPKiiPi, .-__Z8magic_inP2MCPKiiPi
	.align 4
.global __Z5magicP2MCPi;
.type __Z5magicP2MCPi, STT_FUNC;
__Z5magicP2MCPi:
.LFB4:
	P0 = R0;
	[--sp] = ( r7:4 );

.LCFI6:
	P2 = R1;
	LINK 0;
.LCFI7:
	P1 = 64 (X);
	R0 = [P0+16];
	R3 = [P0+20];
	R3 = R3 - R0;
	R7 = [P0];
	R2 = [P0+4];
	R6 = [P0+8];
	R4 = R3 >>> 6;
	R1 = R0;
	LSETUP (.L15, .L17) LC1 = P1;
.L15:
// 3 "kern.cpp" 1
	R3 = R6 * R2 (T);
// 0 "" 2
	R7 = R7 - R3;
// 3 "kern.cpp" 1
	R3 = R6 * R7 (T);
// 0 "" 2
	R2 = R2 + R3;
	R3 = [P2];
// 3 "kern.cpp" 1
	R5 = R1 * R2 (T);
// 0 "" 2
	R3 = R3 + R5;
	[P2++] = R3;
.L17:
	R1 = R1 + R4;
	R4 <<= 6;
	R4 = R0 + R4;
	UNLINK;
	R1 = [P0+12];
	[P0+16] = R4;
// 3 "kern.cpp" 1
	R7 = R7 * R1 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R2 * R1 (T);
// 0 "" 2
	[P0] = R7;
	[P0+4] = R2;
	( r7:4 ) = [sp++];

	rts;
.LFE4:
	.size	__Z5magicP2MCPi, .-__Z5magicP2MCPi
	.align 4
.global __Z3pafP3PAFPi;
.type __Z3pafP3PAFPi, STT_FUNC;
__Z3pafP3PAFPi:
.LFB5:
	P1 = R0;
	[--sp] = ( r7:4, p5:3 );

.LCFI8:
	LINK 0;
.LCFI9:
	B0 = R0;
	P5.H = _SIN;
	P2 = [P1+4];
	R7 = [P1+8];
	P4 = [P1+16];
	R6 = [P1];
	R2 = P2;
	R2 *= R7;
	I2 = R2;
	P3 = [P1+12];
	R3 = P2;
	R6 = R6 + R3;
	R5 = ROT R7 BY 0 ||
	R0 = [P1+20] ||
	nop;
	R7 += 1;
	R5 *= R6;
	R7 *= R6;
	M1 = P2;
	I1.H = _BELL;
	M2 = R0;
	P1 = R1;
	I3 = P3;
	B1 = P4;
	I0 = R2;
	B2 = R6;
	I2 += M1;
	R1 = P4;
	P5.L = _SIN;
	I1.L = _BELL;
	R0 = 256 (X);
	R4 = 1023 (X);
	P0 = 64 (X);
.L19:
	R2 = R6 >> 23;
	P2 = R2;
	P2 = P5 + (P2 << 2);
	R2 = [P2];
// 3 "kern.cpp" 1
	R3 = R2 * R2 (T);
// 0 "" 2
	P4 = R3;
	R3 = R5 >> 22;
	R3 = R3 + R0;
	R3 = R3 & R4;
	P2 = R3;
	R3 = R7 >> 22;
	R3 = R3 + R0;
	R3 = R3 & R4;
	P2 = P5 + (P2 << 2);
	P3 = [P2];
	P2 = R3;
	R2 = P3;
	B3 = P3;
	P2 = P5 + (P2 << 2);
	R3 = [P2];
	R3 = R3 - R2;
	R2 = I3;
// 3 "kern.cpp" 1
	R2 = R2 * R3 (T);
// 0 "" 2
	P2 = R2;
	R2 = P4;
	R2 >>= 21;
	P3 = R2;
	P4 = I1;
	P3 = P4 + (P3 << 2);
	R3 = [P3];
	P3 = B3;
	P2 = P3 + P2;
// 3 "kern.cpp" 1
	R2 = R1 * R3 (T);
// 0 "" 2
	R3 = P2;
// 3 "kern.cpp" 1
	R2 = R2 * R3 (T);
// 0 "" 2
	P2 = R2;
	R2 = [P1];
	R3 = P2;
	R2 = R2 + R3;
	[P1++] = R2;
	R2 = M2;
	R1 = R1 + R2;
	R3 = I0;
	R2 = I2;
	R5 = R5 + R3;
	R7 = R7 + R2;
	P0 += -1;
	cc =P0==0;
	if !cc jump .L20;
	R0 = M1;
	R0 <<= 6;
	P2 = R0;
	P1 = M1;
	R0 = M2;
	P3 = B2;
	R0 <<= 6;
	P2 -= P1;
	R1 = B1;
	P4 = B0;
	P2 = P2 + P3;
	R0 = R1 + R0;
	[P4] = P2;
	[P4+16] = R0;
	UNLINK;
	( r7:4, p5:3 ) = [sp++];

	rts;
.L20:
	R3 = M1;
	R6 = R6 + R3;
	jump.s .L19;
.LFE5:
	.size	__Z3pafP3PAFPi, .-__Z3pafP3PAFPi
	.align 4
.global __Z8halfbandPiS_;
.type __Z8halfbandPiS_, STT_FUNC;
__Z8halfbandPiS_:
.LFB6:
	[--sp] = ( r7:6, p5:3 );

.LCFI10:
	P0.H = _HB;
	LINK 0;
.LCFI11:
	P1 = R1;
	P2 = R0;
	P0.L = _HB;
	P4 = 32 (X);
	LSETUP (.L23, .L25) LC1 = P4;
.L23:
	P5 = P2;
	R1 = [P2+24];
	R0 = [P1];
	R0 = R0 + R1;
	[P1] = R0;
	P2 += 4;
	R1 = [P5];
	R0 = [P2+40];
	R0 = R1 + R0;
	R3 = [P2+36];
	R1 = [P2];
	R1 = R1 + R3;
	R6 = [P2+32];
	R3 = [P2+4];
	R3 = R3 + R6;
	R2 = [P0];
	R6 = [P2+28];
// 3 "kern.cpp" 1
	R2 = R2 * R0 (T);
// 0 "" 2
	R0 = [P0+4];
// 3 "kern.cpp" 1
	R0 = R0 * R1 (T);
// 0 "" 2
	R1 = [P0+8];
// 3 "kern.cpp" 1
	R7 = R1 * R3 (T);
// 0 "" 2
	R3 = [P2+8];
	M0 = R7;
	R1 = [P0+12];
	R3 = R3 + R6;
// 3 "kern.cpp" 1
	R7 = R1 * R3 (T);
// 0 "" 2
	P5 = R7;
	R6 = [P2+24];
	R3 = [P2+12];
	R3 = R3 + R6;
	R7 = [P2+20];
	R6 = [P2+16];
	R1 = [P0+16];
	R7 = R6 + R7;
// 3 "kern.cpp" 1
	R3 = R1 * R3 (T);
// 0 "" 2
	R0 = R2 + R0;
	R1 = [P0+20];
// 3 "kern.cpp" 1
	R1 = R1 * R7 (T);
// 0 "" 2
	R7 = M0;
	R2 = P5;
	R0 = R0 + R7;
	R0 = R0 + R2;
	R0 = R0 + R3;
	R0 = R0 + R1;
	P3 = R0;
	P5 = [P1+4];
	P1 += 8;
	P5 = P5 + P3;
.L25:
	[P1+-4] = P5;
	UNLINK;
	( r7:6, p5:3 ) = [sp++];

	rts;
.LFE6:
	.size	__Z8halfbandPiS_, .-__Z8halfbandPiS_
	.align 4
.global __Z10magic_halfP2MCPi;
.type __Z10magic_halfP2MCPi, STT_FUNC;
__Z10magic_halfP2MCPi:
.LFB7:
	P0 = R0;
	[--sp] = ( r7:4 );

.LCFI12:
	P2 = R1;
	LINK 0;
.LCFI13:
	P1 = 32 (X);
	R0 = [P0+16];
	R4 = [P0+20];
	R4 = R4 - R0;
	R7 = [P0];
	R2 = [P0+4];
	R6 = [P0+8];
	R4 >>>= 5;
	R1 = R0;
	LSETUP (.L27, .L29) LC1 = P1;
.L27:
// 3 "kern.cpp" 1
	R3 = R6 * R2 (T);
// 0 "" 2
	R7 = R7 - R3;
// 3 "kern.cpp" 1
	R3 = R6 * R7 (T);
// 0 "" 2
	R2 = R2 + R3;
	R3 = [P2];
// 3 "kern.cpp" 1
	R5 = R1 * R2 (T);
// 0 "" 2
	R3 = R3 + R5;
	[P2++] = R3;
.L29:
	R1 = R1 + R4;
	R4 <<= 5;
	R4 = R0 + R4;
	UNLINK;
	R1 = [P0+12];
	[P0+16] = R4;
// 3 "kern.cpp" 1
	R7 = R7 * R1 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R2 * R1 (T);
// 0 "" 2
	[P0] = R7;
	[P0+4] = R2;
	( r7:4 ) = [sp++];

	rts;
.LFE7:
	.size	__Z10magic_halfP2MCPi, .-__Z10magic_halfP2MCPi
	.align 4
.global __Z9referencePjPiS0_;
.type __Z9referencePjPiS0_, STT_FUNC;
__Z9referencePjPiS0_:
.LFB8:
	[--sp] = ( r7:5, p5:3 );

.LCFI14:
	P3 = R0;
	P4 = R1;
	R5.H = 41847;
	P0 = R2;
	R5.L = 60992;
	R6 = [P3];
	P5.H = _TAB;
	R2.H = 653;
	LINK 0;
.LCFI15:
	R7 = [P4];
	R5 = R6 + R5;
	P5.L = _TAB;
	R2.L = 57273;
	P1 = 64 (X);
	LSETUP (.L31, .L33) LC1 = P1;
.L31:
	R6 = R6 + R2;
	R0 = R6 >> 24;
	P2 = R0;
	P2 = P5 + (P2 << 2);
	R3 = [P2];
	R3 = R3 - R7;
	R3 >>>= 4;
	R7 = R7 + R3;
.L33:
	[P0++] = R7;
	UNLINK;
	[P3] = R5;
	[P4] = R7;
	( r7:5, p5:3 ) = [sp++];

	rts;
.LFE8:
	.size	__Z9referencePjPiS0_, .-__Z9referencePjPiS0_
	.align 4
.global __Z6magic2P2MCS0_Pi;
.type __Z6magic2P2MCS0_Pi, STT_FUNC;
__Z6magic2P2MCS0_Pi:
.LFB9:
	P2 = R1;
	[--sp] = ( r7:4, p5:3 );

.LCFI16:
	P3 = R0;
	LINK 0;
.LCFI17:
	B1 = R1;
	P4 = [P2+16];
	P1 = R2;
	R0 = [P3+16];
	R3 = [P3+20];
	I3 = R0;
	R3 = R3 - R0;
	R3 >>>= 6;
	B0 = R3;
	R0 = P4;
	R3 = [P2+20];
	R3 = R3 - R0;
	R3 >>>= 6;
	R4 = [P3];
	R6 = [P3+4];
	R5 = [P2];
	R7 = [P2+4];
	I1 = P4;
	P5 = [P3+8];
	R1 = [P2+8];
	I2 = R3;
	R2 = I3;
	P0 = 64 (X);
	LSETUP (.L35, .L37) LC1 = P0;
.L35:
	R3 = P5;
// 3 "kern.cpp" 1
	R3 = R3 * R6 (T);
// 0 "" 2
	R4 = R4 - R3;
	R3 = P5;
// 3 "kern.cpp" 1
	R3 = R3 * R4 (T);
// 0 "" 2
	R6 = R6 + R3;
// 3 "kern.cpp" 1
	R3 = R1 * R7 (T);
// 0 "" 2
	R5 = R5 - R3;
// 3 "kern.cpp" 1
	R3 = R1 * R5 (T);
// 0 "" 2
	R7 = R7 + R3;
// 3 "kern.cpp" 1
	R3 = R2 * R6 (T);
// 0 "" 2
	P4 = R3;
// 3 "kern.cpp" 1
	R3 = R0 * R7 (T);
// 0 "" 2
	I0 = R3;
	P2 = [P1];
	R3 = B0;
	M0 = P4;
	R2 = R2 + R3;
	I0 += M0;
	P4 = I0;
	P2 = P4 + P2;
	R3 = I2;
	[P1++] = P2;
.L37:
	R0 = R0 + R3;
	R0 = [P3+12];
// 3 "kern.cpp" 1
	R4 = R4 * R0 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R6 = R6 * R0 (T);
// 0 "" 2
	R0 = B0;
	R1 = I3;
	R0 <<= 6;
	P2 = B1;
	R0 = R1 + R0;
	[P3+16] = R0;
	R0 = [P2+12];
// 3 "kern.cpp" 1
	R5 = R5 * R0 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R7 = R7 * R0 (T);
// 0 "" 2
	R0 = I2;
	R0 <<= 6;
	R1 = I1;
	R0 = R1 + R0;
	[P3] = R4;
	[P3+4] = R6;
	[P2] = R5;
	[P2+4] = R7;
	[P2+16] = R0;
	UNLINK;
	( r7:4, p5:3 ) = [sp++];

	rts;
.LFE9:
	.size	__Z6magic2P2MCS0_Pi, .-__Z6magic2P2MCS0_Pi
	.align 4
.global __Z10magic_flatP2MCPi;
.type __Z10magic_flatP2MCPi, STT_FUNC;
__Z10magic_flatP2MCPi:
.LFB10:
	P0 = R0;
	[--sp] = ( r7:5 );

.LCFI18:
	LINK 0;
.LCFI19:
	P2 = R1;
	P1 = 64 (X);
	R7 = [P0];
	R2 = [P0+4];
	R6 = [P0+8];
	R5 = [P0+16];
	LSETUP (.L39, .L41) LC1 = P1;
.L39:
// 3 "kern.cpp" 1
	R1 = R6 * R2 (T);
// 0 "" 2
	R3 = [P2];
	R7 = R7 - R1;
// 3 "kern.cpp" 1
	R1 = R6 * R7 (T);
// 0 "" 2
	R2 = R2 + R1;
// 3 "kern.cpp" 1
	R1 = R5 * R2 (T);
// 0 "" 2
	R3 = R3 + R1;
.L41:
	[P2++] = R3;
	UNLINK;
	R0 = [P0+12];
// 3 "kern.cpp" 1
	R7 = R7 * R0 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R2 * R0 (T);
// 0 "" 2
	[P0] = R7;
	[P0+4] = R2;
	( r7:5 ) = [sp++];

	rts;
.LFE10:
	.size	__Z10magic_flatP2MCPi, .-__Z10magic_flatP2MCPi
	.align 4
.global __Z4paf2P4PAF2Pi;
.type __Z4paf2P4PAF2Pi, STT_FUNC;
__Z4paf2P4PAF2Pi:
.LFB11:
	P2 = R0;
	[--sp] = ( r7:4, p5:3 );

.LCFI20:
	LINK 0;
.LCFI21:
	I3 = R0;
	I0.H = _HSIN;
	P3 = [P2];
	R0 = [P2+8];
	R2 = [P2+16];
	B2 = R0;
	B3 = P3;
	P3 = [P2+12];
	B1 = R2;
	R0 = [P2+24];
	R2 = [P2+28];
	M1 = P3;
	P3 = [P2+32];
	P5.H = _COS;
	M2.H = _BELL;
	P1 = R1;
	P4 = [P2+4];
	R4 = [P2+20];
	I2 = R0;
	I1 = R2;
	R5 = [P2+36];
	B0 = P3;
	R6 = P3;
	R7 = B1;
	R3 = B2;
	R1 = B3;
	I0.L = _HSIN;
	P5.L = _COS;
	M2.L = _BELL;
	P0 = 64 (X);
	LSETUP (.L43, .L45) LC1 = P0;
.L43:
	R0 = P4;
	R1 = R1 + R0;
	R0 = R1 >> 23;
	P2 = R0;
	R2 = M1;
	P3 = I0;
	R3 = R3 + R2;
	R0 = I2;
	P2 = P3 + (P2 << 2);
	R2 = [P2];
// 3 "kern.cpp" 1
	R2 = R2 * R2 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R0 * R2 (T);
// 0 "" 2
	R0 = R3 >> 22;
	P2 = R0;
	R2 >>= 21;
	R7 = R7 + R4;
	P2 = P5 + (P2 << 2);
	P3 = [P2];
	P2 = R2;
	M0 = P3;
	P3 = M2;
	P2 = P3 + (P2 << 2);
	R2 = [P2];
// 3 "kern.cpp" 1
	R0 = R6 * R2 (T);
// 0 "" 2
	R2 = R7 >> 22;
	P3 = R2;
	P2 = R0;
	R0 = M0;
	R6 = R6 + R5;
	P3 = P5 + (P3 << 2);
	R2 = [P3];
	R2 = R2 - R0;
	R0 = I1;
// 3 "kern.cpp" 1
	R2 = R0 * R2 (T);
// 0 "" 2
	R0 = M0;
	R2 = R0 + R2;
	R0 = P2;
// 3 "kern.cpp" 1
	R2 = R0 * R2 (T);
// 0 "" 2
	R0 = [P1];
	R2 = R0 + R2;
.L45:
	[P1++] = R2;
	R1 = P4;
	R2 = B3;
	R1 <<= 6;
	P2 = I3;
	R1 = R2 + R1;
	R0 = M1;
	[P2] = R1;
	R0 <<= 6;
	R1 = B2;
	R0 = R1 + R0;
	[P2+8] = R0;
	R4 <<= 6;
	R2 = B1;
	R5 <<= 6;
	R0 = B0;
	R4 = R2 + R4;
	R5 = R0 + R5;
	[P2+16] = R4;
	[P2+32] = R5;
	UNLINK;
	( r7:4, p5:3 ) = [sp++];

	rts;
.LFE11:
	.size	__Z4paf2P4PAF2Pi, .-__Z4paf2P4PAF2Pi
	.align 4
.global __Z4paf1P4PAF2Pi;
.type __Z4paf1P4PAF2Pi, STT_FUNC;
__Z4paf1P4PAF2Pi:
.LFB12:
	P2 = R0;
	[--sp] = ( r7:4, p5:3 );

.LCFI22:
	LINK 0;
.LCFI23:
	I1 = R0;
	P3.H = _HSIN;
	R0 = [P2];
	R2 = [P2+8];
	B0 = R0;
	I3 = R2;
	R3 = [P2+24];
	R2 = [P2+32];
	P4.H = _BELL;
	P5.H = _COS;
	P1 = R1;
	R0 = [P2+4];
	R4 = [P2+12];
	I0 = R3;
	R5 = [P2+36];
	I2 = R2;
	R6 = R2;
	R7 = I3;
	R1 = B0;
	P3.L = _HSIN;
	P4.L = _BELL;
	P5.L = _COS;
	P0 = 64 (X);
	LSETUP (.L47, .L49) LC1 = P0;
.L47:
	R1 = R1 + R0;
	R3 = R1 >> 23;
	P2 = R3;
	R3 = I0;
	R7 = R7 + R4;
	P2 = P3 + (P2 << 2);
	R2 = [P2];
// 3 "kern.cpp" 1
	R2 = R2 * R2 (T);
// 0 "" 2
// 3 "kern.cpp" 1
	R2 = R3 * R2 (T);
// 0 "" 2
	R2 >>= 21;
	P2 = R2;
	R3 = R7 >> 22;
	P2 = P4 + (P2 << 2);
	R2 = [P2];
	P2 = R3;
// 3 "kern.cpp" 1
	R2 = R6 * R2 (T);
// 0 "" 2
	R6 = R6 + R5;
	P2 = P5 + (P2 << 2);
	R3 = [P2];
// 3 "kern.cpp" 1
	R2 = R2 * R3 (T);
// 0 "" 2
	R3 = [P1];
	R2 = R3 + R2;
.L49:
	[P1++] = R2;
	R1 = B0;
	R0 <<= 6;
	R0 = R1 + R0;
	P2 = I1;
	[P2] = R0;
	R4 <<= 6;
	R0 = I3;
	R5 <<= 6;
	R1 = I2;
	R4 = R0 + R4;
	R5 = R1 + R5;
	[P2+8] = R4;
	[P2+32] = R5;
	UNLINK;
	( r7:4, p5:3 ) = [sp++];

	rts;
.LFE12:
	.size	__Z4paf1P4PAF2Pi, .-__Z4paf1P4PAF2Pi
	.align 4
.global __Z9halfband4PiS_;
.type __Z9halfband4PiS_, STT_FUNC;
__Z9halfband4PiS_:
.LFB13:
	[--sp] = ( r7:7, p5:5 );

.LCFI24:
	R3 = 1 (X);
	R7 = 9 (X);
	LINK 0;
.LCFI25:
	P1 = R1;
	P2 = R0;
	R7 <<= 27;
	R3 <<= 27;
	P0 = 32 (X);
	LSETUP (.L51, .L53) LC1 = P0;
.L51:
	P5 = P2;
	R1 = [P2+8];
	R0 = [P1];
	R0 = R0 + R1;
	[P1] = R0;
	R0 = [P2+8];
	R2 = [P2+4];
	P2 += 4;
	R2 = R2 + R0;
	R1 = [P2+8];
	R0 = [P5];
// 3 "kern.cpp" 1
	R2 = R7 * R2 (T);
// 0 "" 2
	R0 = R0 + R1;
// 3 "kern.cpp" 1
	R0 = R3 * R0 (T);
// 0 "" 2
	R2 = R2 - R0;
	R0 = [P1+4];
	R2 = R0 + R2;
	[P1+4] = R2;
.L53:
	P1 += 8;
	UNLINK;
	( r7:7, p5:5 ) = [sp++];

	rts;
.LFE13:
	.size	__Z9halfband4PiS_, .-__Z9halfband4PiS_
	.ident	"GCC: (GNU) 8.0.0 20171013 (experimental)"
