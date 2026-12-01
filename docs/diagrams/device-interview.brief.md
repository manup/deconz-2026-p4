# device-interview

Question:  What does a new device's interview ask, in which order, and when does it give up?
Point:     The interview asks one thing at a time, from the node descriptor to the items a
           matchexpr reads, each simple descriptor and each read a turn of its own state; any
           state asks again after a failed attempt and fails the interview on the third; it ends
           in DONE, which the match waits for, or FAILED, which a START asks again.
Boxes:     the states of InterviewState: IDLE, NODE_DESC, ACTIVE_EP, SIMPLE_DESC, BASIC, READ,
           DONE, FAILED
Arrows:    START from IDLE; answered along the path; the next endpoint and the next item as loops;
           the shortcuts to DONE: no endpoints, no endpoint serving Basic, nothing to read; the
           third attempt failed into FAILED from any asking state; START again from FAILED
Highlight: DONE; on the site, the state the interview is in, played through a device with two
           endpoints, Basic on the first, one matchexpr item, and a Simple_Desc answer that does
           not come
Motion:    one loop of 27 s, not to scale: each step about 2.6 s where the code waits up to 31 s
           for a confirm and 10 s for an answer (INTERVIEW_CONFIRM_WITHIN_MS,
           INTERVIEW_ANSWER_WITHIN_MS); the step and the attempt as Interview_Handle counts them:
           a new step for every request sent, the resend included, attempts from 1 on entering a
           state
Left out:  the busy case, which costs no attempt; the deadlines' values; how the device layer
           reads the answers; the stale-event count
