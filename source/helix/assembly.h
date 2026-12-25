/* ***** BEGIN LICENSE BLOCK ***** 
 * Version: RCSL 1.0/RPSL 1.0 
 *  
 * Portions Copyright (c) 1995-2002 RealNetworks, Inc. All Rights Reserved. 
 *      
 * The contents of this file, and the files included with this file, are 
 * subject to the current version of the RealNetworks Public Source License 
 * Version 1.0 (the "RPSL") available at 
 * http://www.helixcommunity.org/content/rpsl unless you have licensed 
 * the file under the RealNetworks Community Source License Version 1.0 
 * (the "RCSL") available at http://www.helixcommunity.org/content/rcsl, 
 * in which case the RCSL will apply. You may also obtain the license terms 
 * directly from RealNetworks.  You may not use this file except in 
 * compliance with the RPSL or, if you have a valid RCSL with RealNetworks 
 * applicable to this file, the RCSL.  Please see the applicable RPSL or 
 * RCSL for the rights, obligations and limitations governing use of the 
 * contents of the file.  
 *  
 * This file is part of the Helix DNA Technology. RealNetworks is the 
 * developer of the Original Code and owns the copyrights in the portions 
 * it created. 
 *  
 * This file, and the files included with this file, is distributed and made 
 * available on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER 
 * EXPRESS OR IMPLIED, AND REALNETWORKS HEREBY DISCLAIMS ALL SUCH WARRANTIES, 
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY, FITNESS 
 * FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT. 
 * 
 * Technology Compatibility Kit Test Suite(s) Location: 
 *    http://www.helixcommunity.org/content/tck 
 * 
 * Contributor(s): 
 *  
 * ***** END LICENSE BLOCK ***** */

/* Changed for dsi-music (Dec 2026): the per-platform inline assembly is replaced
 * by plain C, which GCC turns into SMULL, SMLAL and CLZ on the ARM9. */

#ifndef _ASSEMBLY_H
#define _ASSEMBLY_H

typedef long long Word64;

static inline int MULSHIFT32(int x, int y) { return (int)(((Word64)x * y) >> 32); }
static inline int FASTABS(int x) { unsigned s = x >> 31; return (int)(((unsigned)x ^ s) - s); }
static inline int CLZ(int x) { return x ? __builtin_clz((unsigned)x) : 32; }
static inline Word64 MADD64(Word64 sum, int x, int y) { return sum + (Word64)x * y; }
static inline Word64 SHL64(Word64 x, int n) { return x << n; }
static inline Word64 SAR64(Word64 x, int n) { return x >> n; }

#endif
