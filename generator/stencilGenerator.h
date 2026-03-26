/*
 FOGSim, simulator for interconnection networks.
 http://fuentesp.github.io/fogsim/
 Copyright (C) 2017 University of Cantabria

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#ifndef STENCILGENERATOR_H
#define STENCILGENERATOR_H

#include "generatorModule.h"
#include <tuple>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <queue>
using namespace std;

enum StencilFSMState {
    WAITING = 0,            // Waiting to start
    COMPUTE = 1,            // Computing
    EXCHANGE = 2,           // exchanging information in halo
    COLLECTIVEALLREDUCE = 3,// performing collective operation
    DONE = 4                // done with all iterations
};

class stencilGenerator: public generatorModule {
private:
    vector<tuple<unsigned int, unsigned int>> *exchangeSendMessages;  // {dst,nflits}
    const unsigned int exchangeRecvMessages;
    StencilFSMState state;
    unsigned int iteration;
    unordered_map<unsigned int, unsigned int> exchangeRecvCount;  // [iter]=count
    unordered_map<unsigned int, unordered_set<unsigned int>> collectiveRecv; // [iter]=RecvSet
    unsigned int collectiveOffset; // current offset
    unsigned long long endComputationCycle;
    queue<flitModule *> pendingExchangeSendFlits;
    queue<flitModule *> pendingCollectiveSendFlits;
    void generateCollectiveMessage();
    void processCollectiveRecvMessages();
    void generateExchangeSendFlits();
    void tryToSendFlit(queue<flitModule *> *srcQueue);
protected:
    const int instance;
    const int node;

public:
    stencilGenerator(int interArrivalTime, string name, int sourceLabel, int pPos, int aPos, int hPos,
            switchModule *switchM, vector<tuple<unsigned int, unsigned int>> *exchangeSendMessages,
            unsigned int exchangeRecvMessages, int instance, int node);
    ~stencilGenerator();
    void action() override;
    flitModule* generateFlit(FlitType flitType = RESPONSE, int destId = -1) override;
    void consumeFlit(flitModule *flit, int input_port, int input_channel) override;
    unsigned int getCurrIteration();
    bool isDone();
};

#endif /* STENCILGENERATOR_H */
