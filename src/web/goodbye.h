#ifndef WEB_GOODBYE_H
#define WEB_GOODBYE_H

/* After every frame. */
void Web_KeepGoodbye(void);
/* The game has said goodbye itself. */
void Web_ForgetGoodbye(void);

/* For the network: a packet that is for the relay and not for the server. */
int Web_MakingGoodbye(void);
void Web_GoodbyeLeft(int sent);
int Web_LeaveGoodbye(const void *data, int length);

#endif
