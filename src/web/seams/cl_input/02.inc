/* Included by src/PC/client_mp/cl_input.c in the browser build (COD2_HOSTED). */
        /* One packet for every frame passes the relay's limit of 400 a second when the player's
         * frame rate does, and the rest of that second is lost. Leave 4 ms between two, 250 a
         * second. The next packet carries every move since the last. A server in this page has
         * no relay. */
        if (clc->netchan.remoteAddress.type != NA_LOOPBACK) {
            cl = *(clientActive_t **)imp_cl;
            outPacket = &cl->outPackets[(clc->netchan.outgoingSequence - 1) & 31];
            if (cls.realtime - outPacket->p_realtime < 4)
                goto not_ready;
        }
