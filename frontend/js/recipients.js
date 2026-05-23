/**
 * Hospital Blood Bank Automation System - Recipients Controller
 */

document.addEventListener('DOMContentLoaded', () => {
    // Selectors
    const tableBody = document.getElementById('recipients-table-tbody');
    const searchInput = document.getElementById('search-input');
    const urgencyFilter = document.getElementById('filter-urgency');
    
    // Modal Selectors
    const recipientModal = document.getElementById('recipient-modal');
    const modalTitle = document.getElementById('modal-title');
    const recipientForm = document.getElementById('recipient-form');
    const addRecipientBtn = document.getElementById('add-recipient-btn');
    const closeModalBtn = document.getElementById('close-modal-btn');
    const cancelModalBtn = document.getElementById('cancel-modal-btn');
    
    // Form field selectors
    const recipientIdInput = document.getElementById('edit-recipient-id');
    const nameInput = document.getElementById('recipient-name');
    const dobInput = document.getElementById('recipient-dob');
    const genderSelect = document.getElementById('recipient-gender');
    const bgSelect = document.getElementById('recipient-bg');
    const urgencySelect = document.getElementById('recipient-urgency');
    const phoneInput = document.getElementById('recipient-phone');
    const wardInput = document.getElementById('recipient-ward');
    const doctorInput = document.getElementById('recipient-doctor');
    const diagnosisInput = document.getElementById('recipient-diagnosis');

    let allRecipients = []; // Cache list of recipients

    /**
     * Loads the entire database recipient/patient logs.
     */
    async function fetchRecipients() {
        try {
            const response = await apiRequest('/api/recipients');
            if (!response || !response.ok) return;

            allRecipients = await response.json();
            renderRecipients(allRecipients);
        } catch (err) {
            console.error('Error fetching recipients:', err);
        }
    }

    /**
     * Renders filtered recipient list on the retro grid table.
     */
    function renderRecipients(recipientsList) {
        tableBody.innerHTML = '';

        if (recipientsList.length === 0) {
            tableBody.innerHTML = '<tr><td colspan="9" style="text-align: center; color: var(--cream-dim);">No patients logged in the system.</td></tr>';
            return;
        }

        recipientsList.forEach(recip => {
            const tr = document.createElement('tr');
            
            // Urgency styling classification
            let badgeClass = 'badge-normal';
            if (recip.urgency === 'Urgent') badgeClass = 'badge-urgent';
            if (recip.urgency === 'Critical') badgeClass = 'badge-critical';
            if (recip.urgency === '-') badgeClass = 'badge-expired';

            const txDoneBadge = recip.transaction_status === 'transaction done'
                ? ` <span class="badge badge-available" style="font-size:0.7rem; margin-left:5px; vertical-align:middle; background-color: var(--wine-mid); border-color: var(--wine-glow);">TX DONE</span>`
                : '';

            tr.innerHTML = `
                <td>${recip.recipient_id}</td>
                <td class="text-glow">${recip.full_name}${txDoneBadge}</td>
                <td class="text-gold" style="font-weight:bold;">${recip.blood_group}</td>
                <td>
                    <div>${recip.date_of_birth}</div>
                    <div style="font-size:0.8rem; color:var(--cream-dim);">${recip.gender}</div>
                </td>
                <td>${recip.attending_doctor || 'N/A'}</td>
                <td>${recip.ward || 'N/A'}</td>
                <td style="max-width:200px; overflow:hidden; text-overflow:ellipsis; white-space:nowrap;" title="${recip.diagnosis || ''}">
                    ${recip.diagnosis || 'None'}
                </td>
                <td><span class="badge ${badgeClass}">${recip.urgency}</span></td>
                <td>
                    <button class="btn btn-secondary edit-btn" data-id="${recip.recipient_id}" style="font-size: 0.9rem; padding: 4px 10px;">
                        Edit
                    </button>
                    <button class="btn btn-danger delete-btn" data-id="${recip.recipient_id}" style="font-size: 0.9rem; padding: 4px 10px;">
                        Delete
                    </button>
                </td>
            `;

            // Bind click handlers to actions
            tr.querySelector('.edit-btn').addEventListener('click', () => openEditModal(recip));
            tr.querySelector('.delete-btn').addEventListener('click', () => deleteRecipient(recip.recipient_id));

            tableBody.appendChild(tr);
        });
    }

    /**
     * Local client filters without server spamming.
     */
    function applyFilters() {
        const query = searchInput.value.toLowerCase().trim();
        const urgencyVal = urgencyFilter.value;

        const filtered = allRecipients.filter(recip => {
            const matchesQuery = recip.full_name.toLowerCase().includes(query);
            const matchesUrgency = urgencyVal === "" || recip.urgency === urgencyVal;
            return matchesQuery && matchesUrgency;
        });

        renderRecipients(filtered);
    }

    searchInput.addEventListener('input', applyFilters);
    urgencyFilter.addEventListener('change', applyFilters);

    /**
     * Modal Lifecycle controls
     */
    function openCreateModal() {
        recipientForm.reset();
        recipientIdInput.value = '';
        modalTitle.innerText = 'Register Patient Profile';
        recipientModal.classList.add('show');
    }

    function openEditModal(recip) {
        modalTitle.innerText = `Edit Patient [ID: ${recip.recipient_id}]`;
        recipientIdInput.value = recip.recipient_id;
        nameInput.value = recip.full_name;
        dobInput.value = recip.date_of_birth;
        genderSelect.value = recip.gender;
        bgSelect.value = recip.blood_group;
        urgencySelect.value = recip.urgency;
        phoneInput.value = recip.phone || '';
        wardInput.value = recip.ward || '';
        doctorInput.value = recip.attending_doctor || '';
        diagnosisInput.value = recip.diagnosis || '';
        
        recipientModal.classList.add('show');
    }

    function closeModal() {
        recipientModal.classList.remove('show');
    }

    addRecipientBtn.addEventListener('click', openCreateModal);
    closeModalBtn.addEventListener('click', closeModal);
    cancelModalBtn.addEventListener('click', closeModal);

    // Save/Submit Form
    recipientForm.addEventListener('submit', async (e) => {
        e.preventDefault();

        const id = recipientIdInput.value;
        const isEdit = id !== '';

        const payload = {
            full_name: nameInput.value.trim(),
            date_of_birth: dobInput.value,
            gender: genderSelect.value,
            blood_group: bgSelect.value,
            urgency: urgencySelect.value,
            phone: phoneInput.value.trim() || null,
            ward: wardInput.value.trim() || null,
            attending_doctor: doctorInput.value.trim() || null,
            diagnosis: diagnosisInput.value.trim() || null
        };

        const endpoint = isEdit ? `/api/recipients/${id}` : '/api/recipients';
        const method = isEdit ? 'PUT' : 'POST';

        try {
            const response = await apiRequest(endpoint, {
                method,
                body: JSON.stringify(payload)
            });

            if (response && response.ok) {
                closeModal();
                fetchRecipients(); // refresh
            } else {
                const err = await response.json();
                alert(`Error: ${err.error || 'Failed to save patient profile.'}`);
            }
        } catch (err) {
            console.error('Save failed:', err);
        }
    });

    /**
     * Triggers record deletion after user approval confirmation.
     */
    async function deleteRecipient(recipientId) {
        if (!confirm(`Are you absolutely sure you want to delete Patient Profile ID ${recipientId}? This action cannot be undone.`)) {
            return;
        }

        try {
            const response = await apiRequest(`/api/recipients/${recipientId}`, {
                method: 'DELETE'
            });

            if (response && response.ok) {
                fetchRecipients();
            } else {
                const err = await response.json();
                alert(`Error: ${err.error || 'Failed to delete patient profile.'}`);
            }
        } catch (err) {
            console.error('Delete failed:', err);
        }
    }

    // Initial triggers
    fetchRecipients();
});
