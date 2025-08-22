#ifndef __IAT_H
#define __IAT_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#include "qisr.h"
#include "msp_cmn.h"
#include "msp_errors.h"

#define	BUFFER_SIZE	4096
#define FRAME_LEN	640 
#define HINTS_SIZE  100

#define LOGIN_PARAMS "appid = ba60462a, work_dir = ." 
#define SESSION_BEGIN_PARAMS "sub = iat, domain = iat, language = zh_cn, accent = mandarin, sample_rate = 16000, result_type = plain, result_encoding = utf8"



void run_iat(const char* audio_file, const char* session_begin_params);

extern char rec_result[BUFFER_SIZE];

#endif
