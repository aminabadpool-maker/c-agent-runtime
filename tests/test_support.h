#ifndef C_AGENT_TEST_SUPPORT_H
#define C_AGENT_TEST_SUPPORT_H

#if defined(__ANDROID__)
#define C_AGENT_TEST_SHELL "/data/data/com.termux/files/usr/bin/sh"
#else
#define C_AGENT_TEST_SHELL "/bin/sh"
#endif

#endif
