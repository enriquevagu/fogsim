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

#include "stencilGenerator.h"
#include "algorithm"

#include <limits>

#define DST 0
#define FLITS 1
#define DEBUGSTENCIL false

// SRC: https://stackoverflow.com/questions/3272424/compute-fast-log-base-2-ceiling
int ceil_log2(unsigned long long x)
{
  static const unsigned long long t[6] = {
    0xFFFFFFFF00000000ull,
    0x00000000FFFF0000ull,
    0x000000000000FF00ull,
    0x00000000000000F0ull,
    0x000000000000000Cull,
    0x0000000000000002ull
  };

  int y = (((x & (x - 1)) == 0) ? 0 : 1);
  int j = 32;
  int i;

  for (i = 0; i < 6; i++) {
    int k = (((x & t[i]) == 0) ? 0 : j);
    y += k;
    x >>= k;
    j >>= 1;
  }

  return y;
}

stencilGenerator::stencilGenerator(int interArrivalTime, string name, int sourceLabel, int pPos, int aPos, int hPos,
            switchModule *switchM, vector<tuple<unsigned int, unsigned int>> *exchangeSM,
            unsigned int exchangeRM, int inst, int n) :
		generatorModule(interArrivalTime, name, sourceLabel, pPos, aPos, hPos, switchM),
        exchangeSendMessages(exchangeSM),
        exchangeRecvMessages(exchangeRM),
        instance(inst),
        node(n) {
	assert(g_traffic == STENCIL);
	assert(g_flit_size == g_packet_size); // Ensure Virtual Cut-Through
        assert(g_stencil_compute_delay > 0);
        if (this->instance != -1) {
            assert(g_gen_2_trace_map[sourceLabel].trace_id == this->instance);
            assert(g_gen_2_trace_map[sourceLabel].trace_node == this->node);
            assert(g_trace_2_gen_map[this->instance][this->node].at(0) == sourceLabel);
        } else {
            assert(this->node == -1);
        }
        this->iteration = 0;
        if (this->instance != -1) {
            this->state = StencilFSMState::WAITING;
            this->collectiveOffset = numeric_limits<unsigned int>::max();
        } else
            this->state = StencilFSMState::DONE;
        
#if DEBUGSTENCIL
        if (this->instance != -1) {
            cout << "stencilGenerator: " << sourceLabel << " in pPos: " << pPos << " aPos: " << aPos << " hPos: " 
                    << hPos << " corresponding to instance: " << this->instance << " and node: " << this->node << endl; 
            cout << "\tExchange Send Messages: ";
            for (int i=0; i < exchangeSendMessages->size(); i++) {
                cout << "Destination=" << get<DST>(exchangeSendMessages->at(i)) << " Flits=" << std::get<FLITS>(exchangeSendMessages->at(i)) << " - ";
            }
            cout << endl;
        }
#endif
}

stencilGenerator::~stencilGenerator() {
    assert(this->state == StencilFSMState::DONE);
}

void stencilGenerator::action() {
	/* Skip those nodes without a mapped process from the benchmark */
	if (instance == -1) return;
        
        StencilFSMState nextState;
        
#if DEBUGSTENCIL
                cout << "Cycle: " << g_cycle << " Instance: " << instance << " node: " << node;
#endif
        
        // Control FSM
        switch (state) {
            case StencilFSMState::WAITING:
#if DEBUGSTENCIL
                cout << " current: WAITING and next: COMPUTE" << endl;
#endif
                nextState = StencilFSMState::COMPUTE;
                endComputationCycle = g_cycle + g_stencil_compute_delay;
                break;
            case StencilFSMState::COMPUTE:
#if DEBUGSTENCIL
                cout << " current: COMPUTE ";
#endif
                if (g_cycle < endComputationCycle) {
#if DEBUGSTENCIL
                    cout << " until cycle: " << endComputationCycle << " and next: COMPUTE" << endl;
#endif
                    nextState = state;
                } else {
                    // Are there messages to send or to receive?
                    if (exchangeSendMessages->size() > 0 || exchangeRecvMessages > 0) {
#if DEBUGSTENCIL
                        cout << " and there are messages to send or receive, so next : EXCHANGE" << endl;
#endif
                        nextState = StencilFSMState::EXCHANGE;
                        generateExchangeSendFlits();
                        
                    } else {
#if DEBUGSTENCIL
                        cout << " and there are not messages to send or receive, so next : COLLECTIVEALLREDUCE" << endl;
#endif
                        nextState = StencilFSMState::COLLECTIVEALLREDUCE;
                        collectiveOffset = 1;
                        generateCollectiveMessage();
                    }
                }
                break;
            case StencilFSMState::EXCHANGE:
#if DEBUGSTENCIL
                cout << " current: EXCHANGE, pendingExchangeSendFlits: " 
                        << pendingExchangeSendFlits.size() << " exchangeRevCount: " << exchangeRecvCount[iteration];
#endif
                // If there are pending messages to send or to receive -> continue
                if (pendingExchangeSendFlits.size() > 0 || exchangeRecvCount[iteration] < exchangeRecvMessages) {
#if DEBUGSTENCIL
                    cout << " there are pending messages to send or receive, so next: EXCHANGE" << endl;
#endif
                    nextState = state;
                } else {// passing to COLLECTIVEALLREDUCE
#if DEBUGSTENCIL
                    cout << " there are not pending messages to send or receive, so next: COLLECTIVEALLREDUCE" << endl;
#endif
                    nextState = StencilFSMState::COLLECTIVEALLREDUCE;
                    collectiveOffset = 1;
                    generateCollectiveMessage();
                }
                break;
            case StencilFSMState::COLLECTIVEALLREDUCE:
#if DEBUGSTENCIL
                cout << " current: COLLECTIVEALLREDUCE, pendingCollectiveSendFlits: " 
                        << pendingCollectiveSendFlits.size() << " collectiveRecv: " << collectiveRecv.at(iteration).size();
#endif
                if (collectiveOffset < g_trace_nodes[0] || pendingCollectiveSendFlits.size()) {
#if DEBUGSTENCIL
                    cout << " there are pending collective messages, so continue in: COLLECTIVEALLREDUCE" << endl;
#endif
                    nextState = state;
                } else {
#if DEBUGSTENCIL
                    cout << " there are not pending collective messages, the iteration is finished";
#endif
                    // finishing iteration
                    int rem = exchangeRecvCount.erase(iteration);
                    assert(rem == 1 || exchangeRecvMessages == 0);
                    assert(collectiveRecv.at(iteration).size() == ceil_log2(g_trace_nodes[0]));
                    int res = collectiveRecv.erase(iteration);
                    assert(res == 1);
                    // if collective has finished and all iterations have been done, finish
                    if (++iteration == g_stencil_iterations) {
#if DEBUGSTENCIL
                    cout << " and there are not more iterations, so next: DONE" << endl;
#endif
                        nextState = StencilFSMState::DONE;
                    } else {// pending iterations... going to compute!
#if DEBUGSTENCIL
                    cout << " and there are more iterations, so next: COMPUTE" << endl;
#endif
                        nextState = StencilFSMState::COMPUTE;
                        endComputationCycle = g_cycle + g_stencil_compute_delay;
                    }
                }
                break;
            case StencilFSMState::DONE:
#if DEBUGSTENCIL
                cout << " has been finished" << endl;;
#endif
                nextState = state;
                break;
            default:
                assert(false); // unknown state
        }
        
        // Update current state
        state = nextState;
        
        // Manage actions to do this cycle
        switch (state) {
            case StencilFSMState::WAITING:
                assert(false); // this state can not be scheduled for next cycle
                break;
            case StencilFSMState::COMPUTE:
                // do nothing: cycle is advanced after each action
                break;
            case StencilFSMState::EXCHANGE:
                // sending
                if (pendingExchangeSendFlits.size() > 0)
                    tryToSendFlit(&pendingExchangeSendFlits);
                // and/or receiving
                break;
            case StencilFSMState::COLLECTIVEALLREDUCE:
                // all reduce!
                if (pendingCollectiveSendFlits.size() > 0)
                    tryToSendFlit(&pendingCollectiveSendFlits);
                processCollectiveRecvMessages();
                break;
            case StencilFSMState::DONE:
                // do nothing
                break;
            default:
                assert(false); // unknown state
        }

	assert((ULONG_MAX - sum_injection_probability) >= injection_probability);
	sum_injection_probability += injection_probability;
        
        return;
}

void stencilGenerator::generateExchangeSendFlits() {
    assert(state == StencilFSMState::COMPUTE);
    for (int i=0; i < exchangeSendMessages->size(); i++) { // Each destination
        for (int j=0; j < std::get<FLITS>(exchangeSendMessages->at(i)); j++) {
            int destId = g_trace_2_gen_map[instance][get<DST>(exchangeSendMessages->at(i))].at(0);
            int destSw = int(destId / g_p_computing_nodes_per_router);
            flitModule *genFlit = new flitModule(g_tx_packet_counter, g_tx_flit_counter, 0, sourceLabel, 
                    destId, destSw, 0, true, true);
            m_injVC = this->getInjectionVC(destId, FlitType::RESPONSE);
            assert(destId >= 0 && destId < g_number_generators && m_injVC >= 0);
            genFlit->flitType = FlitType::RESPONSE;
            genFlit->channel = m_injVC;
            genFlit->assignedRing = iteration;
            pendingExchangeSendFlits.push(genFlit);
        }
    }
    assert(pendingExchangeSendFlits.size() > 0);
}

void stencilGenerator::tryToSendFlit(queue<flitModule *> *srcQueue) {
    assert(state == StencilFSMState::EXCHANGE || state == StencilFSMState::COLLECTIVEALLREDUCE);
    flit = srcQueue->front();
    assert(flit != NULL);
    assert(flit->destId >= 0 && flit->destId < g_number_generators);
    assert(((stencilGenerator *) g_generators_list[flit->destId])->instance == this->instance);
    assert(flit->sourceId == this->sourceLabel);
    switchM->routing->setValNode(flit);
    this->determinePaths(flit);
    if (g_cycle == 0 || g_cycle >= lastTimeSent + g_packet_size) {
        if (rand() / ((double) RAND_MAX + 1) < ((double) injection_probability / 100.0)) {
            if (switchM->switchModule::getCredits(this->pPos, 0, flit->channel) >= g_flit_size) {
                flit->packetId = g_tx_packet_counter;
                flit->flitId = g_tx_flit_counter;
                switchM->injectFlit(this->pPos, flit->channel, flit);
                switchM->packetsInj++;
                g_tx_packet_counter++;
                // the flit tx counter is incremented by switch at injections
                lastTimeSent = g_cycle;
		flit->inCycle = g_cycle;
                flit->inCyclePacket = g_cycle;
                m_packet_in_cycle = g_cycle;
                flit = NULL;
                srcQueue->pop();
            }
        }
    }
}

void stencilGenerator::generateCollectiveMessage() {
    assert(collectiveOffset < g_trace_nodes[0]);
    int destId = (node + collectiveOffset) % g_trace_nodes[0]; // node
    destId = g_trace_2_gen_map[instance][destId].at(0); // generatorId
    int destSw = int(destId / g_p_computing_nodes_per_router);
    flitModule *genFlit = new flitModule(g_tx_packet_counter, g_tx_flit_counter, 0, sourceLabel, 
                    destId, destSw, 0, true, true);
    m_injVC = this->getInjectionVC(destId, FlitType::ALLREDUCE);
    assert(destId >= 0 && destId < g_number_generators && m_injVC >= 0);
    genFlit->flitType = FlitType::ALLREDUCE;
    genFlit->channel = m_injVC;
    genFlit->assignedRing = iteration; // re-  use field assignedRing to pass iteration
    pendingCollectiveSendFlits.push(genFlit);
}

void stencilGenerator::processCollectiveRecvMessages() {
    assert(state == StencilFSMState::COLLECTIVEALLREDUCE);
    while(true) { // process as much as possible
        int srcNode = (collectiveOffset > node) 
            ? node + g_trace_nodes[0] - collectiveOffset 
            : node - collectiveOffset;
        if (collectiveRecv[iteration].count(srcNode) > 0) {
            collectiveOffset <<= 1;
            
            if (collectiveOffset < g_trace_nodes[0]) // collective not finished!
                generateCollectiveMessage();
        } else {
            // not yet received, break now and wait
            break;
        }
    }
}


flitModule* stencilGenerator::generateFlit(FlitType flitType, int destId) {
    assert(false);
}

void stencilGenerator::consumeFlit(flitModule *flit, int input_port, int input_channel) {
    assert(state != StencilFSMState::WAITING && state != StencilFSMState::DONE);
    assert(instance != -1);
    assert(((stencilGenerator *) g_generators_list[flit->sourceId])->instance == this->instance);
    
    if (flit->flitType == FlitType::RESPONSE) {
        exchangeRecvCount[flit->assignedRing]++;
    } else if (flit->flitType == FlitType::ALLREDUCE) {
        int srcId = g_gen_2_trace_map[flit->sourceId].trace_node;
        bool res = collectiveRecv[flit->assignedRing].insert(srcId).second;
        assert(res);
    } else {
        assert(false);
    }
    generatorModule::consumeFlit(flit, input_port, input_channel); // consume deletes the flit
}

unsigned int stencilGenerator::getCurrIteration() {
    return iteration;
}

bool stencilGenerator::isDone() {
    return state == StencilFSMState::DONE;
}
