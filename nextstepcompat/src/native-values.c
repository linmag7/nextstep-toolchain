/* Correct the HPPA labs result. SPDX-License-Identifier: 0BSD */
#include <sys/types.h>

/* HPPA can negate positive inputs, including LONG_MAX. The magnitude of
   LONG_MIN is outside the result range of ISO C labs. */
long ns33_labs(long value)
{
  return value < 0 ? (long)(0UL - (unsigned long)value) : value;
}
