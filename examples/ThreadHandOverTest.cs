using System;
using System.Threading;

class ThreadHandOverTest
{
    static volatile int turn;
    const int Rounds = 200;

    // Each thread spins until it is its turn: the spinning thread must hand execution over, also from a called method.
    static void WaitForTurn(int me)
    {
        while (turn != me)
        {
        }
    }

    static void Player(object state)
    {
        int me = (int)state;
        for (int round = 0; round < Rounds; round++)
        {
            WaitForTurn(me);
            turn = 1 - me;
        }
    }

    static int Main()
    {
        Thread other = new Thread(Player);
        other.Start(1);

        int handOvers = 0;
        for (int round = 0; round < Rounds; round++)
        {
            while (turn != 0)
            {
            }
            turn = 1;
            handOvers++;
        }
        other.Join();

        Console.WriteLine("hand-overs: " + handOvers);
        Console.WriteLine("final turn: " + turn);
        return 0;
    }
}
