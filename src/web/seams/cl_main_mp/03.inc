/* Keep the refresh alive without allocating a slot or starting its clock. */
                if (!Host_TakeServerPing((unsigned int)Sys_Milliseconds())) {
                    status = 1;
                    break;
                }
