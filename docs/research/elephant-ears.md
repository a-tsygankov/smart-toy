# How elephants talk with their ears

December 22, 2026. Andrey: "Make it use his large ears to articulate. Check how it's done online or in real videos." This is the source list for Trumbo's ear motions in the simulator (`EarPose` in `toy/backends/shared/companion3d.hpp`).

## Real elephants

From the [Elephant Ethogram](https://www.elephantvoices.org/the-elephant-ethogram-user-guide) of ElephantVoices, a library of behaviours described from field video. The descriptions were read; the clips themselves could not be played here.

| Behaviour | What the ears do | Used for |
| --- | --- | --- |
| [Listening](https://www.elephantvoices.org/the-elephant-ethogram/constellation/listening) | spread and stiff, head raised | listening: wide and lifted, almost still, one ear cupped |
| [Rapid ear-flapping](https://www.elephantvoices.org/the-elephant-ethogram/rapid-ear-flapping) | raised, vigorous fast flaps, in greetings and bonding | happy |
| [Ear-lifting](https://www.elephantvoices.org/the-elephant-ethogram/ear-lifting) | spread, tops above the head; females with infants | caring |
| [Ear-spreading](https://www.elephantvoices.org/the-elephant-ethogram/ear-spreading) | out at about 90° | surprise, trumpet |
| [Ear-waving](https://www.elephantvoices.org/the-elephant-ethogram/ear-wave) | the upper part swings, the loose edge follows as a wave | the tip trails the root in every motion |
| Resting | relaxed, flop forward | sleep, sad |
| [Cooling](https://core.ac.uk/download/304911144.pdf) | on average 8 flaps a minute, once forward and once back | idle |

[Ear-folding](https://www.elephantvoices.org/the-elephant-ethogram/ear-folding) (the lower half pushed under and back) goes with threats, so Trumbo does not use it as a gesture; a soft fold only shapes the hanging sad ear.

## Animated elephants

- For *Dumbo* (2019) MPC modelled the ears on African elephants, gave animators a rig with strong dynamics, and added cloth simulation afterwards ([fxguide](https://www.fxguide.com/?p=245726)).
- Animators had to watch the ears' shape because it "could portray something different" from the acting ([AWN](https://awn.com/vfxworld/how-mpc-animated-high-flying-elephant-tim-burtons-dumbo)).
- Loose parts keep moving after the body stops and start later than it ([follow through and overlapping action](https://en.wikipedia.org/wiki/Follow_through_and_overlapping_action)).

## What was built from it

Each ear has five angles (lift, forward, curl along its length, fold of the lower half, flop of the top) and a stretch, and bends like cloth. The tip is where the root was 85 ms ago, and turns of the head drag both ears.

Speech uses the ears as hands. This part is our invention, not elephant behaviour: every 1.7 seconds a phrase picks one of six gestures (to you, on the one side, on the other, a shrug, a secret behind the ear, a small bow) and the mouth level marks the beat. The character's idle bits use them too: ears go first when he looks around, shake with a giggle, circle when dizzy. Two more movements are for play: waving an ear and peekaboo behind both ears.
